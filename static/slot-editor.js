(() => {
    "use strict";

    // Shared add/edit slot dialog and slot mutation logic. The markup is
    // injected before Alpine starts so both the home page and edit page use
    // the exact same dialog without duplicating it in their HTML.
    const MODAL_TEMPLATE = `
        <!-- Add / edit pop-up: nothing is created or saved until the user confirms -->
        <div class="modal-backdrop" x-show="showModal" x-cloak @click.self="closeModal()"
            @keydown.escape.window="closeModal()">
            <form class="modal" role="dialog" aria-modal="true" aria-labelledby="modal-title" @submit.prevent="submitModal()">
                <h2 id="modal-title" x-text="editingId === null ? 'Nuova riga' : 'Modifica riga'"></h2>
                <p class="modal-subtitle" x-show="editingId === null">
                    Inserisci materia, argomento e orari. I campi sopra sono precompilati: puoi modificarli liberamente.
                </p>
                <p class="modal-subtitle" x-show="editingId !== null">
                    Aggiorna i dati dello slot e conferma.
                </p>

                <template x-if="modalError">
                    <div class="modal-error" role="alert" x-text="modalError"></div>
                </template>

                <div class="warning-box" role="status"
                    x-show="draftOverlapWarning()" x-text="draftOverlapWarning()"></div>

                <div class="field">
                    <label for="draft-materia">Materia *</label>
                    <input id="draft-materia" class="field-input" type="text" list="materie-list"
                        placeholder="Es. Matematica, Storia, Pausa…"
                        autocomplete="off"
                        x-model="draft.materia"
                        @input="clearError('materia')"
                        :aria-invalid="errors.materia ? 'true' : 'false'"
                        aria-describedby="materia-hint materia-error" />
                    <datalist id="materie-list">
                        <template x-for="m in existingMaterie()" :key="m">
                            <option :value="m"></option>
                        </template>
                    </datalist>
                    <div class="chip-row" x-show="existingMaterie().length > 0" aria-label="Materie già usate">
                        <template x-for="m in existingMaterie()" :key="m">
                            <button type="button" class="chip"
                                :class="{ 'subject-accent': !isPausaName(m) }"
                                :style="\`--subject-hue: \${subjectHue(m)}\`"
                                @click="draft.materia = m; clearError('materia')">
                                <span class="subject-dot" aria-hidden="true" x-show="!isPausaName(m)"></span>
                                <span x-text="m"></span>
                            </button>
                        </template>
                    </div>
                    <p class="field-hint" id="materia-hint">Scegli dalle proposte o scrivi una nuova materia.</p>
                    <p class="field-error" id="materia-error" x-show="errors.materia" x-text="errors.materia"></p>
                </div>

                <div class="field">
                    <label for="draft-argomento">Argomento</label>
                    <input id="draft-argomento" class="field-input" type="text"
                        placeholder="Es. Equazioni di secondo grado, esercizi p. 42…"
                        autocomplete="off" x-model="draft.argomento" />
                </div>

                <div class="time-grid">
                    <div class="field">
                        <label id="start-label" for="draft-start-date">Data e ora di inizio *</label>
                        <div class="datetime-inputs" role="group" aria-labelledby="start-label">
                            <input id="draft-start-date" type="text" inputmode="numeric" maxlength="10"
                                class="field-input datetime-date" placeholder="2026-12-21"
                                autocomplete="off" spellcheck="false"
                                aria-label="Data di inizio, formato AAAA-MM-GG"
                                aria-describedby="start-format-hint start-error"
                                x-model="draft.startDate"
                                @input="onDraftPartInput('start', 'date', $event)"
                                @change="onDraftPartInput('start', 'date', $event)"
                                :aria-invalid="errors.start ? 'true' : 'false'" />
                            <input id="draft-start-time" type="text" inputmode="numeric" maxlength="5"
                                class="field-input datetime-time" placeholder="16:00"
                                autocomplete="off" spellcheck="false"
                                aria-label="Ora di inizio, formato HH:MM a 24 ore"
                                aria-describedby="start-format-hint start-error"
                                x-model="draft.startTime"
                                @input="onDraftPartInput('start', 'time', $event)"
                                @change="onDraftPartInput('start', 'time', $event)"
                                :aria-invalid="errors.start ? 'true' : 'false'" />
                            <button type="button" class="datetime-picker-btn"
                                @click="openDateTimePicker('start', $event.currentTarget)"
                                aria-label="Apri il calendario per scegliere data e ora di inizio"
                                aria-haspopup="dialog" title="Apri calendario">
                                <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><rect x="3" y="4" width="18" height="18" rx="2"></rect><line x1="16" y1="2" x2="16" y2="6"></line><line x1="8" y1="2" x2="8" y2="6"></line><line x1="3" y1="10" x2="21" y2="10"></line></svg>
                            </button>
                        </div>
                        <p class="field-hint" id="start-format-hint">ISO 24 ore: AAAA-MM-GG HH:MM</p>
                        <p class="field-error" id="start-error" x-show="errors.start" x-text="errors.start"></p>
                    </div>
                    <div class="field">
                        <label id="end-label" for="draft-end-date">Data e ora di fine *</label>
                        <div class="datetime-inputs" role="group" aria-labelledby="end-label">
                            <input id="draft-end-date" type="text" inputmode="numeric" maxlength="10"
                                class="field-input datetime-date" placeholder="2026-12-21"
                                autocomplete="off" spellcheck="false"
                                aria-label="Data di fine, formato AAAA-MM-GG"
                                aria-describedby="end-format-hint end-error"
                                x-model="draft.endDate"
                                @input="onDraftPartInput('end', 'date', $event)"
                                @change="onDraftPartInput('end', 'date', $event)"
                                :aria-invalid="errors.end ? 'true' : 'false'" />
                            <input id="draft-end-time" type="text" inputmode="numeric" maxlength="5"
                                class="field-input datetime-time" placeholder="17:00"
                                autocomplete="off" spellcheck="false"
                                aria-label="Ora di fine, formato HH:MM a 24 ore"
                                aria-describedby="end-format-hint end-error"
                                x-model="draft.endTime"
                                @input="onDraftPartInput('end', 'time', $event)"
                                @change="onDraftPartInput('end', 'time', $event)"
                                :aria-invalid="errors.end ? 'true' : 'false'" />
                            <button type="button" class="datetime-picker-btn"
                                @click="openDateTimePicker('end', $event.currentTarget)"
                                aria-label="Apri il calendario per scegliere data e ora di fine"
                                aria-haspopup="dialog" title="Apri calendario">
                                <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><rect x="3" y="4" width="18" height="18" rx="2"></rect><line x1="16" y1="2" x2="16" y2="6"></line><line x1="8" y1="2" x2="8" y2="6"></line><line x1="3" y1="10" x2="21" y2="10"></line></svg>
                            </button>
                        </div>
                        <p class="field-hint" id="end-format-hint">ISO 24 ore: AAAA-MM-GG HH:MM</p>
                        <p class="field-error" id="end-error" x-show="errors.end" x-text="errors.end"></p>
                    </div>
                </div>

                <div class="field">
                    <span class="field-group-label" id="duration-label">Durata</span>
                    <div class="chip-row" role="group" aria-labelledby="duration-label">
                        <button type="button" class="chip" :class="{ 'chip-active': durationPreset === 30 }"
                            @click="applyDuration(30)">30 min</button>
                        <button type="button" class="chip" :class="{ 'chip-active': durationPreset === 45 }"
                            @click="applyDuration(45)">45 min</button>
                        <button type="button" class="chip" :class="{ 'chip-active': durationPreset === 60 }"
                            @click="applyDuration(60)">1 ora</button>
                        <button type="button" class="chip" :class="{ 'chip-active': durationPreset === 90 }"
                            @click="applyDuration(90)">1 h 30</button>
                        <button type="button" class="chip" :class="{ 'chip-active': durationPreset === 120 }"
                            @click="applyDuration(120)">2 ore</button>
                        <button type="button" class="chip" :class="{ 'chip-active': durationPreset === 'next' }"
                            :disabled="!nextSlotForDraft()" :title="nextSlotOptionTitle()"
                            @click="applyDurationUntilNext()">Fino al prossimo slot</button>
                    </div>
                    <div class="duration-current-row" x-show="draftDurationMinutes() !== null">
                        <label for="draft-duration">Durata attuale:</label>
                        <input id="draft-duration" type="text" class="duration-inline-input"
                            x-model="durationInput"
                            placeholder="es. 1h 30m"
                            autocomplete="off"
                            spellcheck="false"
                            title="Usa h per le ore e m per i minuti (es. 1h 30m)"
                            aria-label="Durata attuale; usa h per le ore e m per i minuti"
                            :aria-invalid="durationInputInvalid ? 'true' : 'false'"
                            @input="onDurationInput($event)"
                            @blur="normalizeDurationInput()"
                            @keydown.enter.prevent="normalizeDurationInput()" />
                        <span class="duration-format-hint">h = ore, m = minuti</span>
                    </div>
                    <p class="field-error" x-show="durationInputInvalid">
                        Formato durata non valido. Usa h e m, ad esempio 1h 30m.
                    </p>
                </div>

                <div class="modal-actions">
                    <button type="button" class="btn-stats-toggle modal-stats-toggle"
                        x-show="editingId !== null"
                        :class="{ 'is-excluded': editingId !== null && isStatsExcluded(editingId) }"
                        :aria-pressed="editingId !== null ? isStatsExcluded(editingId).toString() : 'false'"
                        :title="editingId !== null && isStatsExcluded(editingId) ? 'Escluso dalle statistiche' : 'Escludi dalle statistiche'"
                        @click="toggleEditingStatsExclusion()"
                        x-text="editingId !== null && isStatsExcluded(editingId) ? 'Escluso dalle statistiche' : 'Escludi dalle statistiche'"></button>
                    <button type="button" @click="closeModal()" :disabled="saving">Annulla</button>
                    <button type="submit" class="button-primary" :disabled="saving">
                        <span x-show="!saving" x-text="editingId === null ? 'Aggiungi riga' : 'Salva modifiche'"></span><span x-show="saving">Salvataggio…</span>
                    </button>
                </div>
            </form>
        </div>
    `;

    function injectModal() {
        const root = document.getElementById("slot-editor-root");
        if (!root || root.dataset.slotEditorMounted === "true") return;
        root.innerHTML = MODAL_TEMPLATE;
        root.dataset.slotEditorMounted = "true";
    }

    function create() {
        return {
            // Modal state: draft holds the form values; editingId is null when adding
            showModal: false,
            editingId: null,
            // Date/time parts are kept separate so they can be shown as
            // ISO text (AAAA-MM-GG + HH:MM 24h) in every browser locale
            draft: { startDate: "", startTime: "", endDate: "", endTime: "", materia: "", argomento: "" },
            errors: {},
            modalError: "",
            durationPreset: null,
            durationInput: "",
            durationInputInvalid: false,
            saving: false,

            saveStatus: "idle", // idle | saving | saved | error
            lastSavedAt: null,
            excludedStatsIds: [],

            /* ---------- Host hooks ---------- */
            editorAllSlots() {
                if (Array.isArray(this.slots)) return this.slots;
                if (Array.isArray(this.schedule)) return this.schedule;
                return [];
            },
            editorSlotsMutated() {},
            highlightSlot() {},

            /* ---------- Statistics exclusions ---------- */
            readExcludedStatsIds() {
                return window.PianoStudio && window.PianoStudio.getExcludedStatsSlots
                    ? window.PianoStudio.getExcludedStatsSlots()
                    : [];
            },
            saveExcludedStatsIds(ids) {
                this.excludedStatsIds = window.PianoStudio && window.PianoStudio.setExcludedStatsSlots
                    ? window.PianoStudio.setExcludedStatsSlots(ids)
                    : ids;
            },
            adoptExcludedStatsFromSlots() {
                const ids = this.editorAllSlots()
                    .filter(slot => slot && slot.excludedFromStats && Number(slot.id) > 0)
                    .map(slot => Number(slot.id));
                this.saveExcludedStatsIds(ids);
            },
            isStatsExcluded(id) {
                const numericId = Number(id);
                const slot = this.editorAllSlots().find(item => Number(item.id) === numericId);
                if (slot && typeof slot.excludedFromStats === "boolean") {
                    return slot.excludedFromStats;
                }
                return this.excludedStatsIds.includes(numericId);
            },
            async toggleStatsExclusion(slot) {
                if (!slot || slot.id === null || slot.id === undefined || slot.id === -1) return;
                const id = Number(slot.id);
                if (!this._statsExclusionPending) this._statsExclusionPending = new Set();
                if (this._statsExclusionPending.has(id)) return;
                this._statsExclusionPending.add(id);

                const targetSlot = this.editorAllSlots().find(item => Number(item.id) === id);
                const wasExcluded = this.isStatsExcluded(id);
                const targetExcluded = !wasExcluded;
                const previousServerValue = targetSlot ? targetSlot.excludedFromStats : undefined;

                if (targetSlot) targetSlot.excludedFromStats = targetExcluded;
                const next = new Set(this.excludedStatsIds);
                if (targetExcluded) next.add(id);
                else next.delete(id);
                this.saveExcludedStatsIds([...next]);

                try {
                    const response = await fetch("slot-exclusion", {
                        method: "POST",
                        headers: {
                            "Content-Type": "application/json",
                        },
                        body: JSON.stringify({ id, excluded: targetExcluded }),
                    });
                    if (!response.ok) {
                        throw new Error(`HTTP ${response.status}`);
                    }
                } catch (error) {
                    console.error("Failed to update stats exclusion:", error);
                    if (targetSlot) targetSlot.excludedFromStats = previousServerValue;
                    const reverted = new Set(this.excludedStatsIds);
                    if (wasExcluded) reverted.add(id);
                    else reverted.delete(id);
                    this.saveExcludedStatsIds([...reverted]);
                    alert("Impossibile aggiornare l'esclusione dalle statistiche. Riprova.");
                } finally {
                    this._statsExclusionPending.delete(id);
                }
            },
            toggleEditingStatsExclusion() {
                if (this.editingId === null) return;
                this.toggleStatsExclusion({ id: this.editingId });
            },
            removeStatsExclusion(id) {
                const numericId = Number(id);
                if (!this.excludedStatsIds.includes(numericId)) return;
                this.saveExcludedStatsIds(this.excludedStatsIds.filter(item => item !== numericId));
            },

            /* ---------- Shared helpers ---------- */
            existingMaterie() {
                const materie = new Set(
                    this.editorAllSlots()
                        .filter(slot => !slot.deleted && slot.materia && slot.materia.trim())
                        .map(slot => slot.materia.trim())
                );
                return [...materie].sort((a, b) => a.localeCompare(b, "it"));
            },
            subjectHue(name) {
                return window.PianoStudio && window.PianoStudio.subjectHue
                    ? window.PianoStudio.subjectHue(name)
                    : 220;
            },
            isPausaName(name) {
                return window.PianoStudio && window.PianoStudio.isPausa
                    ? window.PianoStudio.isPausa(name)
                    : String(name || "").toLowerCase().includes("pausa");
            },
            formatDateTime(value) {
                const date = new Date(value);
                if (isNaN(date)) return "—";
                return date.toLocaleString("it-IT", {
                    weekday: "short",
                    day: "numeric",
                    month: "short",
                    hour: "2-digit",
                    minute: "2-digit",
                    hour12: false,
                });
            },
            toInputDate(value) {
                const date = new Date(value);
                if (isNaN(date)) return "";

                const offset = date.getTimezoneOffset() * 60000;
                return new Date(date - offset)
                    .toISOString()
                    .slice(0, 16);
            },
            // The API stores naive local wall-clock datetimes: sending UTC
            // via toISOString() makes the server return a time shifted by the
            // local UTC offset on the next load.
            toApiDateTime(date) {
                const pad = value => String(value).padStart(2, "0");
                return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}` +
                    `T${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`;
            },
            parseDraftDate(value) {
                if (!value) return null;
                const date = new Date(value);
                return isNaN(date) ? null : date;
            },
            // Strict ISO parts: AAAA-MM-GG + HH:MM (24h). Also rejects
            // rollovers such as 2026-02-31, which Date() would silently shift.
            parseISODateTime(dateValue, timeValue) {
                const dateMatch = /^(\d{4})-(\d{2})-(\d{2})$/.exec((dateValue || "").trim());
                const timeMatch = /^([01]\d|2[0-3]):([0-5]\d)$/.exec((timeValue || "").trim());
                if (!dateMatch || !timeMatch) return null;

                const year = +dateMatch[1], month = +dateMatch[2], day = +dateMatch[3];
                const hour = +timeMatch[1], minute = +timeMatch[2];
                const date = new Date(year, month - 1, day, hour, minute, 0, 0);

                if (date.getFullYear() !== year || date.getMonth() !== month - 1 ||
                    date.getDate() !== day || date.getHours() !== hour ||
                    date.getMinutes() !== minute) {
                    return null;
                }
                return date;
            },
            getDraftDateTime(which, override) {
                const dateValue = override?.part === "date" ? override.value : this.draft[`${which}Date`];
                const timeValue = override?.part === "time" ? override.value : this.draft[`${which}Time`];
                return this.parseISODateTime(dateValue, timeValue);
            },
            setDraftDateTime(which, date) {
                const iso = this.toInputDate(date);
                this.draft[`${which}Date`] = iso.slice(0, 10);
                this.draft[`${which}Time`] = iso.slice(11, 16);
            },

            /* ---------- Add / edit modal ---------- */
            defaultStartDate() {
                // Chain after the last future slot when extending the plan;
                // otherwise start at the next round hour.
                let lastEnd = null;
                for (const slot of this.editorAllSlots()) {
                    if (slot.deleted) continue;
                    const end = new Date(slot.endDateTime);
                    if (!isNaN(end) && (lastEnd === null || end > lastEnd)) {
                        lastEnd = end;
                    }
                }
                if (lastEnd && lastEnd > this.now) {
                    return new Date(lastEnd);
                }
                const start = new Date(this.now);
                start.setMinutes(0, 0, 0);
                start.setHours(start.getHours() + 1);
                return start;
            },
            prefillDraft(start, minutes) {
                const end = new Date(start.getTime() + minutes * 60000);
                this.draft = {
                    startDate: "", startTime: "", endDate: "", endTime: "",
                    materia: "",
                    argomento: "",
                };
                this.setDraftDateTime("start", start);
                this.setDraftDateTime("end", end);
                this.durationPreset = minutes;
                this.syncDurationInput();
            },
            openSlotFromQuery() {
                const params = new URLSearchParams(window.location.search);
                const rawId = params.get("slot");
                if (!rawId) return;
                const id = Number(rawId);
                if (!Number.isInteger(id) || id <= 0) return;
                const slot = this.editorAllSlots().find(item => !item.deleted && item.id === id);
                if (!slot) return;
                this.openEditModal(slot);
                params.delete("slot");
                const query = params.toString();
                const cleanUrl = `${window.location.pathname}${query ? `?${query}` : ""}${window.location.hash}`;
                try {
                    window.history.replaceState({}, "", cleanUrl);
                } catch (error) {
                    // Keep the query string if history replacement is unavailable.
                }
            },
            addModalStartDate() {
                return this.defaultStartDate();
            },
            openAddModal() {
                this.editingId = null;
                this.prefillDraft(this.addModalStartDate(), 60);
                this.openModal();
            },
            openEditModal(slot) {
                if (!slot || slot.id === null || slot.id === undefined) return;
                this.editingId = slot.id;
                this.draft = {
                    startDate: "", startTime: "", endDate: "", endTime: "",
                    materia: slot.materia || "",
                    argomento: slot.argomento || "",
                };
                this.setDraftDateTime("start", new Date(slot.startDateTime));
                this.setDraftDateTime("end", new Date(slot.endDateTime));
                this.durationPreset = this.durationPresetFor(
                    this.getDraftDateTime("start"),
                    this.getDraftDateTime("end"),
                );
                this.syncDurationInput();
                this.openModal();
            },
            openModal() {
                this.errors = {};
                this.modalError = "";
                this.showModal = true;
                document.body.style.overflow = "hidden";
                setTimeout(() => {
                    const input = document.getElementById("draft-materia");
                    if (input) {
                        input.focus();
                        if (this.editingId !== null) input.select();
                    }
                }, 50);
            },
            closeModal(restoreFocus = true) {
                // Cancel/Escape/backdrop: refuse while a save is in flight
                if (!this.showModal || this.saving) {
                    return;
                }
                this.hideModal(restoreFocus);
            },
            hideModal(restoreFocus = true) {
                this.showModal = false;
                this.editingId = null;
                document.body.style.overflow = "";
                if (restoreFocus) {
                    document.getElementById("add-slot-btn")?.focus();
                }
            },
            clearError(field) {
                if (!this.errors[field]) return;
                const errors = { ...this.errors };
                delete errors[field];
                this.errors = errors;
            },
            nextSlotAfter(start) {
                if (!start) return null;
                const dayKey = start.toDateString();
                return this.editorAllSlots()
                    .filter(slot => !slot.deleted && slot.id !== this.editingId)
                    .map(slot => ({ slot, startDate: new Date(slot.startDateTime) }))
                    .filter(item => !Number.isNaN(item.startDate.getTime()) &&
                        item.startDate > start && item.startDate.toDateString() === dayKey)
                    .sort((a, b) => a.startDate - b.startDate)[0]?.slot ?? null;
            },
            nextSlotForDraft() {
                const start = this.getDraftDateTime("start") || this.defaultStartDate();
                return this.nextSlotAfter(start);
            },
            nextSlotOptionTitle() {
                return this.nextSlotForDraft()
                    ? "Imposta la fine all'inizio del prossimo slot di questa giornata"
                    : "Nessuno slot successivo in questa giornata";
            },
            durationPresetFor(start, end) {
                if (!start || !end || end <= start) return null;
                const next = this.nextSlotAfter(start);
                if (next && new Date(next.startDateTime).getTime() === end.getTime()) {
                    return "next";
                }
                const minutes = Math.round((end - start) / 60000);
                return [30, 45, 60, 90, 120].includes(minutes) ? minutes : null;
            },
            applyDurationUntilNext() {
                let start = this.getDraftDateTime("start");
                if (!start) {
                    start = this.defaultStartDate();
                    this.setDraftDateTime("start", start);
                }
                const next = this.nextSlotAfter(start);
                if (!next) return;
                this.setDraftDateTime("end", new Date(next.startDateTime));
                this.durationPreset = "next";
                this.syncDurationInput();
                this.clearError("start");
                this.clearError("end");
            },
            applyDuration(minutes) {
                let start = this.getDraftDateTime("start");
                if (!start) {
                    start = this.defaultStartDate();
                    this.setDraftDateTime("start", start);
                }
                const end = new Date(start.getTime() + minutes * 60000);
                this.setDraftDateTime("end", end);
                this.durationPreset = minutes;
                this.syncDurationInput();
                this.clearError("start");
                this.clearError("end");
            },
            parseDurationInput(value) {
                let text = String(value || "").trim().toLowerCase().replace(/,/g, ".");
                if (!text) return null;
                text = text
                    .replace(/\b(ore|ora)\b/g, "h")
                    .replace(/\b(minuti|minuto|min)\b/g, "m")
                    .replace(/\s+/g, " ")
                    .trim();

                const hoursAndMinutes = /^(\d+(?:\.\d+)?)\s*h(?:\s*(\d+)\s*m?)?$/.exec(text);
                if (hoursAndMinutes) {
                    const hours = parseFloat(hoursAndMinutes[1]);
                    const minutes = hoursAndMinutes[2] ? parseInt(hoursAndMinutes[2], 10) : 0;
                    const total = Math.round(hours * 60 + minutes);
                    return Number.isFinite(total) && total > 0 ? total : null;
                }

                const minutesOnly = /^(\d+)\s*m$/.exec(text);
                if (minutesOnly) {
                    const total = parseInt(minutesOnly[1], 10);
                    return total > 0 ? total : null;
                }

                return null;
            },
            formatDurationInput(minutes) {
                const total = Math.max(0, Math.round(minutes));
                const hours = Math.floor(total / 60);
                const mins = total % 60;
                const parts = [];
                if (hours > 0) parts.push(`${hours}h`);
                if (mins > 0 || hours === 0) parts.push(`${mins}m`);
                return parts.join(" ");
            },
            draftDurationMinutes() {
                const start = this.getDraftDateTime("start");
                const end = this.getDraftDateTime("end");
                if (!start || !end || end <= start) return null;
                return Math.round((end - start) / 60000);
            },
            syncDurationInput() {
                const minutes = this.draftDurationMinutes();
                if (minutes === null) return;
                this.durationInput = this.formatDurationInput(minutes);
                this.durationInputInvalid = false;
            },
            onDurationInput(event) {
                if (event?.target) this.durationInput = event.target.value;
                const minutes = this.parseDurationInput(this.durationInput);
                if (minutes === null) {
                    this.durationInputInvalid = true;
                    return;
                }
                this.durationInputInvalid = false;
                let start = this.getDraftDateTime("start");
                if (!start) {
                    start = this.defaultStartDate();
                    this.setDraftDateTime("start", start);
                }
                const end = new Date(start.getTime() + minutes * 60000);
                this.setDraftDateTime("end", end);
                this.durationPreset = this.durationPresetFor(start, end);
                this.clearError("start");
                this.clearError("end");
            },
            normalizeDurationInput() {
                this.durationInputInvalid = false;
                this.syncDurationInput();
            },
            // Insert the ISO separators automatically so the fields can be
            // filled from the iOS numeric keypad, which has no ":" or "-".
            formatDraftPart(part, raw) {
                const value = String(raw || "").trim();
                if (part === "date") {
                    const normalized = value.replaceAll("/", "-").replaceAll(".", "-");
                    if (normalized.includes("-")) return normalized;
                    const digits = normalized.replace(/\D/g, "");
                    if (digits.length <= 4) return digits;
                    if (digits.length <= 6) return `${digits.slice(0, 4)}-${digits.slice(4)}`;
                    return `${digits.slice(0, 4)}-${digits.slice(4, 6)}-${digits.slice(6, 8)}`;
                }

                const normalized = value.replaceAll(".", ":").replaceAll(",", ":");
                if (normalized.includes(":")) {
                    const shortHour = /^(\d):([0-5]\d)$/.exec(normalized);
                    return shortHour ? `0${shortHour[1]}:${shortHour[2]}` : normalized;
                }
                const digits = normalized.replace(/\D/g, "");
                if (digits.length < 3) return digits;
                const hours = digits.slice(0, 2);
                const minutes = digits.slice(2, 4);
                if (/^([01]\d|2[0-3])$/.test(hours)) return `${hours}:${minutes}`;
                // Three digits such as "930" mean 09:30.
                if (/^\d$/.test(digits[0])) return `0${digits[0]}:${digits.slice(1, 3)}`;
                return normalized;
            },
            // Called on every keystroke in the ISO date/time text fields.
            // The changed part is read from the event because x-model may
            // not have updated the draft yet when this handler runs.
            onDraftPartInput(which, part, event) {
                this.clearError(which);

                if (event?.target) {
                    const value = this.formatDraftPart(part, event.target.value);
                    if (event.target.value !== value) event.target.value = value;
                    this.draft[`${which}${part === "date" ? "Date" : "Time"}`] = value;
                }

                if (which === "end") {
                    this.durationPreset = this.durationPresetFor(
                        this.getDraftDateTime("start"),
                        this.getDraftDateTime("end"),
                    );
                    this.syncDurationInput();
                    return;
                }

                const start = this.getDraftDateTime("start", event?.target ? { part, value: this.draft[`${which}${part === "date" ? "Date" : "Time"}`] } : null);

                if (this.durationPreset === "next") {
                    const next = this.nextSlotAfter(start);
                    if (start && next) {
                        this.setDraftDateTime("end", new Date(next.startDateTime));
                    } else {
                        this.durationPreset = null;
                    }
                    this.syncDurationInput();
                    return;
                }

                // Keep the chosen preset duration when the start moves
                if (!this.durationPreset) {
                    this.syncDurationInput();
                    return;
                }
                if (!start) return;
                const end = new Date(start.getTime() + this.durationPreset * 60000);
                this.setDraftDateTime("end", end);
                this.syncDurationInput();
            },
            openDateTimePicker(which, trigger) {
                if (!window.PianoStudioDatePicker) return;

                const current = this.getDraftDateTime(which);
                const fallback = current || new Date(this.now);
                const value = this.toInputDate(fallback).slice(0, 16);
                window.PianoStudioDatePicker.open({
                    anchor: trigger || document.getElementById(`draft-${which}-date`),
                    mode: "datetime",
                    value,
                    onSelect: (picked) => {
                        const date = this.parseISODateTime(picked.slice(0, 10), picked.slice(11, 16));
                        if (!date) return;
                        this.setDraftDateTime(which, date);
                        this.onDraftPartInput(which);
                    },
                });
            },
            draftDurationText() {
                const minutes = this.draftDurationMinutes();
                if (minutes === null) return "";
                return `Durata attuale: ${this.formatDurationInput(minutes)}`;
            },
            draftOverlapWarning() {
                const start = this.getDraftDateTime("start");
                const end = this.getDraftDateTime("end");
                if (!start || !end || end <= start) return "";

                const overlapping = this.editorAllSlots().find(slot =>
                    !slot.deleted &&
                    slot.id !== this.editingId &&
                    start < new Date(slot.endDateTime) &&
                    new Date(slot.startDateTime) < end
                );
                if (!overlapping) return "";

                return `Attenzione: si sovrappone a «${overlapping.materia || "un altro slot"}» ` +
                    `(${this.formatDateTime(overlapping.startDateTime)} – ${this.formatDateTime(overlapping.endDateTime)}).`;
            },
            validateDraft() {
                const errors = {};

                if (!this.draft.materia.trim()) {
                    errors.materia = "Inserisci la materia (es. Matematica o Pausa).";
                }

                const start = this.getDraftDateTime("start");
                const end = this.getDraftDateTime("end");

                if (!this.draft.startDate && !this.draft.startTime) {
                    errors.start = "Inserisci data e ora di inizio (es. 2026-12-21 16:00).";
                } else if (!start) {
                    errors.start = "Data e ora di inizio non valide: usa il formato ISO a 24 ore AAAA-MM-GG HH:MM (es. 2026-12-21 16:00).";
                }

                if (!this.draft.endDate && !this.draft.endTime) {
                    errors.end = "Inserisci data e ora di fine (es. 2026-12-21 17:00).";
                } else if (!end) {
                    errors.end = "Data e ora di fine non valide: usa il formato ISO a 24 ore AAAA-MM-GG HH:MM (es. 2026-12-21 17:00).";
                } else if (start && end <= start) {
                    errors.end = "La fine deve essere successiva all'inizio.";
                }

                this.errors = errors;
                return Object.keys(errors).length === 0;
            },
            async persistSlots(dtos) {
                const response = await fetch("update", {
                    method: "POST",
                    headers: {
                        "Content-Type": "application/json"
                    },
                    body: JSON.stringify(dtos)
                });

                if (!response.ok) {
                    throw new Error(`HTTP ${response.status}`);
                }

                return response.json();
            },
            async submitModal() {
                if (this.saving) return;
                if (!this.validateDraft()) return;

                const editingId = this.editingId;
                const isNew = editingId === null;
                const dto = {
                    id: isNew ? -1 : editingId,
                    startDateTime: this.toApiDateTime(this.getDraftDateTime("start")),
                    endDateTime: this.toApiDateTime(this.getDraftDateTime("end")),
                    materia: this.draft.materia.trim(),
                    argomento: this.draft.argomento.trim(),
                    deleted: false
                };

                this.saving = true;
                this.modalError = "";
                this.saveStatus = "saving";

                try {
                    const savedSlots = await this.persistSlots([dto]);
                    const saved = savedSlots.find(s =>
                        new Date(s.startDateTime).getTime() === new Date(dto.startDateTime).getTime() &&
                        new Date(s.endDateTime).getTime() === new Date(dto.endDateTime).getTime()
                    ) || savedSlots[0] || dto;

                    if (isNew) {
                        const slot = {
                            id: saved.id,
                            startDateTime: dto.startDateTime,
                            endDateTime: dto.endDateTime,
                            materia: dto.materia,
                            argomento: dto.argomento,
                            excludedFromStats: !!saved.excludedFromStats
                        };
                        this.editorAllSlots().push(slot);
                        this.editorSlotsMutated();
                        this.lastSavedAt = new Date();
                        this.hideModal(false);
                        this.highlightSlot(slot.id);
                    } else {
                        const slot = this.editorAllSlots().find(s => s.id === editingId);
                        if (slot) {
                            slot.startDateTime = dto.startDateTime;
                            slot.endDateTime = dto.endDateTime;
                            slot.materia = dto.materia;
                            slot.argomento = dto.argomento;
                            if (typeof saved.excludedFromStats === "boolean") {
                                slot.excludedFromStats = saved.excludedFromStats;
                            }
                        }
                        this.editorSlotsMutated();
                        const editedId = dto.id;
                        this.lastSavedAt = new Date();
                        this.hideModal(false);
                        this.highlightSlot(editedId);
                    }

                    this.saveStatus = "saved";
                } catch (error) {
                    console.error("Failed to save:", error);
                    this.modalError = "Impossibile salvare la riga. Controlla la connessione e riprova.";
                    this.saveStatus = "error";
                } finally {
                    this.saving = false;
                }
            },

            /* ---------- Delete ---------- */
            async deleteSlot(slot) {
                if (!slot || slot.id === null || slot.id === undefined) return;
                const label = `${slot.materia || "slot"} — ${this.formatDateTime(slot.startDateTime)} – ${this.formatDateTime(slot.endDateTime)}`;
                if (!confirm(`Eliminare questa riga?\n${label}`)) {
                    return;
                }

                const allSlots = this.editorAllSlots();

                // Rows saved through the modal always have a real id,
                // but guard anyway: unsaved rows only exist locally.
                if (slot.id === -1) {
                    const index = allSlots.indexOf(slot);
                    if (index !== -1) allSlots.splice(index, 1);
                    this.editorSlotsMutated();
                    return;
                }

                this.saveStatus = "saving";

                try {
                    await this.persistSlots([{
                        id: slot.id,
                        startDateTime: slot.startDateTime,
                        endDateTime: slot.endDateTime,
                        materia: slot.materia,
                        argomento: slot.argomento,
                        deleted: true
                    }]);
                    const index = allSlots.findIndex(s => s.id === slot.id);
                    if (index !== -1) allSlots.splice(index, 1);
                    this.removeStatsExclusion(slot.id);
                    this.editorSlotsMutated();
                    this.lastSavedAt = new Date();
                    this.saveStatus = "saved";
                } catch (error) {
                    console.error("Failed to delete:", error);
                    this.saveStatus = "error";
                    alert("Impossibile eliminare la riga. Riprova.");
                }
            }
        };
    }

    window.PianoStudioSlotEditor = {
        create,
        injectModal,
    };

    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", injectModal);
    } else {
        injectModal();
    }
})();
