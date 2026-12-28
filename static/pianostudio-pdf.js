/*
 * Client-side PDF export for the Piano di studio web client.
 *
 * Builds a clean A4 PDF ("giorno per giorno") with no external dependencies:
 * each day has its own heading, followed by its slots sorted by start time.
 * The PDF is generated in the browser so it also works offline / as a PWA.
 */
(function (global) {
    "use strict";

    const PAGE_W = 595.28;
    const PAGE_H = 841.89;
    const MARGIN_X = 44;
    const MARGIN_BOTTOM = 56;
    const MAX_Y = PAGE_H - MARGIN_BOTTOM;

    const COLORS = {
        primary: [0.122, 0.306, 0.475], // deep blue
        text: [0.12, 0.16, 0.22],
        muted: [0.39, 0.45, 0.55],
        rule: [0.88, 0.91, 0.94],
        dayBg: [0.93, 0.96, 0.99],
    };

    /* Helvetica / Helvetica-Bold glyph widths for ASCII 32..126 (1/1000 em). */
    const REGULAR_WIDTHS = [
        278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,
        556, 556, 556, 556, 556, 556, 556, 556, 556, 556,
        278, 278, 584, 584, 584, 556, 1015,
        667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611,
        278, 278, 278, 469, 556, 333,
        556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500,
        334, 260, 334, 584,
    ];

    const BOLD_WIDTHS = [
        278, 333, 474, 556, 556, 889, 722, 238, 333, 333, 389, 584, 278, 333, 278, 278,
        556, 556, 556, 556, 556, 556, 556, 556, 556, 556,
        333, 333, 584, 584, 584, 611, 975,
        722, 722, 722, 722, 667, 611, 778, 722, 278, 556, 722, 611, 833, 722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611,
        333, 278, 333, 584, 556, 333,
        556, 611, 556, 611, 556, 333, 611, 611, 278, 278, 556, 278, 889, 611, 611, 611, 611, 389, 556, 333, 611, 556, 778, 556, 556, 500,
        389, 280, 389, 584,
    ];

    /* Widths for non-ASCII characters that NFD normalization cannot reduce. */
    const SPECIAL_WIDTHS = {
        0x00a0: [278, 278],
        0x00c6: [1000, 1000],
        0x00d8: [778, 778],
        0x00df: [611, 611],
        0x00e6: [889, 889],
        0x00f8: [611, 611],
        0x0152: [889, 889],
        0x0153: [889, 889],
        0x2013: [556, 556],
        0x2014: [1000, 1000],
        0x2018: [222, 238],
        0x2019: [222, 238],
        0x201c: [333, 474],
        0x201d: [333, 474],
        0x2026: [1000, 1000],
        0x20ac: [556, 556],
    };

    /* Unicode code points in Windows-1252 (used by WinAnsiEncoding). */
    const CP1252 = {
        0x20ac: 0x80, 0x201a: 0x82, 0x0192: 0x83, 0x201e: 0x84,
        0x2026: 0x85, 0x2020: 0x86, 0x2021: 0x87, 0x02c6: 0x88,
        0x2030: 0x89, 0x0160: 0x8a, 0x2039: 0x8b, 0x0152: 0x8c,
        0x017d: 0x8e, 0x2018: 0x91, 0x2019: 0x92, 0x201c: 0x93,
        0x201d: 0x94, 0x2022: 0x95, 0x2013: 0x96, 0x2014: 0x97,
        0x02dc: 0x98, 0x2122: 0x99, 0x0161: 0x9a, 0x203a: 0x9b,
        0x0153: 0x9c, 0x017e: 0x9e, 0x0178: 0x9f,
    };

    function toWinAnsi(code) {
        if ((code >= 0x20 && code <= 0x7e) || (code >= 0xa0 && code <= 0xff)) {
            return code;
        }
        if (CP1252[code] !== undefined) {
            return CP1252[code];
        }
        if (code === 0x09 || code === 0x0a || code === 0x0d) {
            return 0x20;
        }
        return 0x3f; // "?"
    }

    function pdfLiteral(text) {
        const source = String(text == null ? "" : text);
        let out = "";
        for (let i = 0; i < source.length; i++) {
            let code = source.charCodeAt(i);
            if (code >= 0xd800 && code <= 0xdbff && i + 1 < source.length) {
                const next = source.charCodeAt(i + 1);
                if (next >= 0xdc00 && next <= 0xdfff) {
                    code = (code - 0xd800) * 0x400 + (next - 0xdc00) + 0x10000;
                    i++;
                }
            }
            const byte = toWinAnsi(code);
            if (byte === 0x28 || byte === 0x29 || byte === 0x5c) {
                out += "\\" + String.fromCharCode(byte);
            } else {
                out += String.fromCharCode(byte);
            }
        }
        return out;
    }

    function charWidth(ch, bold) {
        const code = ch.codePointAt(0);
        if (code >= 32 && code <= 126) {
            return (bold ? BOLD_WIDTHS : REGULAR_WIDTHS)[code - 32];
        }
        const special = SPECIAL_WIDTHS[code];
        if (special) {
            return special[bold ? 1 : 0];
        }
        let stripped = ch;
        try {
            stripped = ch.normalize("NFD").replace(/[\u0300-\u036f]/g, "");
        } catch (_) {
            stripped = ch;
        }
        if (stripped && stripped !== ch) {
            let total = 0;
            for (const part of stripped) {
                total += charWidth(part, bold);
            }
            return total || 556;
        }
        return 556;
    }

    function measureText(text, size, bold) {
        let total = 0;
        for (const ch of String(text || "")) {
            total += charWidth(ch, bold);
        }
        return (total / 1000) * size;
    }

    function wrapText(text, maxWidth, size, bold) {
        const source = String(text || "");
        if (!source.trim()) {
            return [];
        }
        const lines = [];
        for (const paragraph of source.split(/\r?\n/)) {
            const words = paragraph.trim().split(/\s+/).filter(Boolean);
            if (words.length === 0) {
                continue;
            }
            let line = "";
            for (const word of words) {
                const candidate = line ? `${line} ${word}` : word;
                if (measureText(candidate, size, bold) <= maxWidth) {
                    line = candidate;
                    continue;
                }
                if (line) {
                    lines.push(line);
                    line = "";
                }
                let piece = "";
                for (const ch of word) {
                    if (piece && measureText(piece + ch, size, bold) > maxWidth) {
                        lines.push(piece);
                        piece = ch;
                    } else {
                        piece += ch;
                    }
                }
                line = piece;
            }
            if (line) {
                lines.push(line);
            }
        }
        return lines;
    }

    function fmt(value) {
        return Number(value).toFixed(2);
    }

    function colorCmd(color) {
        return `${color[0].toFixed(3)} ${color[1].toFixed(3)} ${color[2].toFixed(3)}`;
    }

    function PdfPage() {
        this.ops = [];
    }

    PdfPage.prototype.add = function (op) {
        this.ops.push(op);
    };

    function drawText(page, x, baseline, text, options) {
        const opts = options || {};
        const size = opts.size || 10;
        const bold = !!opts.bold;
        const color = opts.color || COLORS.text;
        let px = x;
        if (opts.align === "right") {
            px -= measureText(text, size, bold);
        } else if (opts.align === "center") {
            px -= measureText(text, size, bold) / 2;
        }
        page.add(
            `BT /${bold ? "F2" : "F1"} ${fmt(size)} Tf ${colorCmd(color)} rg ` +
            `1 0 0 1 ${fmt(px)} ${fmt(PAGE_H - baseline)} Tm (${pdfLiteral(text)}) Tj ET`
        );
    }

    function drawLine(page, x1, y1, x2, y2, width, color) {
        page.add(
            `${fmt(width)} w ${colorCmd(color)} RG ` +
            `${fmt(x1)} ${fmt(PAGE_H - y1)} m ${fmt(x2)} ${fmt(PAGE_H - y2)} l S`
        );
    }

    function fillRect(page, x, yTop, width, height, color) {
        page.add(
            `${colorCmd(color)} rg ${fmt(x)} ${fmt(PAGE_H - yTop - height)} ` +
            `${fmt(width)} ${fmt(height)} re f`
        );
    }

    function PdfDocument() {
        this.pages = [];
        this.current = null;
    }

    PdfDocument.prototype.newPage = function () {
        this.current = new PdfPage();
        this.pages.push(this.current);
        return this.current;
    };

    function pad2(value) {
        return String(value).padStart(2, "0");
    }

    function localDateKey(date) {
        return `${date.getFullYear()}-${pad2(date.getMonth() + 1)}-${pad2(date.getDate())}`;
    }

    function formatDayTitle(date) {
        return date
            .toLocaleDateString("it-IT", {
                weekday: "long",
                day: "numeric",
                month: "long",
                year: "numeric",
            })
            .replace(/^./, (c) => c.toUpperCase());
    }

    function formatTime(date) {
        return date.toLocaleTimeString("it-IT", {
            hour: "2-digit",
            minute: "2-digit",
            hour12: false,
        });
    }

    function formatDuration(slot) {
        const ms = new Date(slot.endDateTime).getTime() - new Date(slot.startDateTime).getTime();
        if (!Number.isFinite(ms) || ms <= 0) {
            return "";
        }
        const minutes = Math.round(ms / 60000);
        if (minutes < 60) {
            return `${minutes} min`;
        }
        const hours = Math.floor(minutes / 60);
        const rest = minutes % 60;
        return rest ? `${hours} h ${rest} min` : `${hours} h`;
    }

    function groupByDay(slots) {
        const groups = [];
        const byKey = new Map();
        const ordered = slots
            .slice()
            .sort((a, b) => new Date(a.startDateTime) - new Date(b.startDateTime));

        for (const slot of ordered) {
            const start = new Date(slot.startDateTime);
            if (Number.isNaN(start.getTime())) {
                continue;
            }
            const key = localDateKey(start);
            let group = byKey.get(key);
            if (!group) {
                group = { key, date: start, slots: [] };
                byKey.set(key, group);
                groups.push(group);
            }
            group.slots.push(slot);
        }
        return groups;
    }

    function drawFirstPageHeader(page, generatedAt, dayCount, slotCount) {
        fillRect(page, MARGIN_X, 44, 4, 54, COLORS.primary);
        drawText(page, MARGIN_X + 14, 63, "Piano di studio", {
            bold: true,
            size: 23,
            color: COLORS.primary,
        });
        drawText(page, MARGIN_X + 14, 80, "Giorno per giorno", {
            size: 10,
            color: COLORS.muted,
        });
        const stats =
            `${dayCount} ${dayCount === 1 ? "giorno" : "giorni"} · ` +
            `${slotCount} ${slotCount === 1 ? "slot" : "slot"}`;
        drawText(page, MARGIN_X + 14, 94, stats, { size: 8.5, color: COLORS.muted });

        const dateStamp = generatedAt.toLocaleDateString("it-IT", {
            day: "2-digit",
            month: "2-digit",
            year: "numeric",
        });
        const timeStamp = generatedAt.toLocaleTimeString("it-IT", {
            hour: "2-digit",
            minute: "2-digit",
            hour12: false,
        });
        drawText(page, PAGE_W - MARGIN_X, 63, `Esportato il ${dateStamp} alle ${timeStamp}`, {
            size: 8.5,
            color: COLORS.muted,
            align: "right",
        });
        drawLine(page, MARGIN_X, 106, PAGE_W - MARGIN_X, 106, 0.8, COLORS.rule);
        return 122;
    }

    function drawRunningHeader(page) {
        drawText(page, MARGIN_X, 40, "Piano di studio", {
            bold: true,
            size: 10,
            color: COLORS.primary,
        });
        drawText(page, PAGE_W - MARGIN_X, 40, "Giorno per giorno", {
            size: 8.5,
            color: COLORS.muted,
            align: "right",
        });
        drawLine(page, MARGIN_X, 51, PAGE_W - MARGIN_X, 51, 0.6, COLORS.rule);
        return 68;
    }

    function drawFooter(page, pageNumber, totalPages) {
        const lineY = PAGE_H - 42;
        const baseline = PAGE_H - 27;
        drawLine(page, MARGIN_X, lineY, PAGE_W - MARGIN_X, lineY, 0.6, COLORS.rule);
        drawText(page, MARGIN_X, baseline, "Piano di studio · giorno per giorno", {
            size: 8,
            color: COLORS.muted,
        });
        drawText(page, PAGE_W - MARGIN_X, baseline, `Pagina ${pageNumber} di ${totalPages}`, {
            size: 8,
            color: COLORS.muted,
            align: "right",
        });
    }

    function drawDayHeader(doc, group, y, continuation) {
        const page = doc.current;
        const fullWidth = PAGE_W - MARGIN_X * 2;
        fillRect(page, MARGIN_X, y, fullWidth, 24, COLORS.dayBg);
        fillRect(page, MARGIN_X, y, 3, 24, COLORS.primary);

        const title = formatDayTitle(group.date) + (continuation ? " (continua)" : "");
        drawText(page, MARGIN_X + 10, y + 16, title, {
            bold: true,
            size: 10.5,
            color: COLORS.primary,
        });
        if (!continuation) {
            const count = group.slots.length;
            drawText(page, PAGE_W - MARGIN_X - 8, y + 16, `${count} ${count === 1 ? "slot" : "slot"}`, {
                size: 8.5,
                color: COLORS.muted,
                align: "right",
            });
        }
        return y + 32;
    }

    function prepareRow(slot) {
        const subject = String(slot.materia || "").trim() || "—";
        const topic = String(slot.argomento || "").trim();
        const contentX = MARGIN_X + 94;
        const contentWidth = PAGE_W - MARGIN_X - contentX;
        const subjectLines = wrapText(subject, contentWidth, 10.5, true);
        const topicLines = topic ? wrapText(topic, contentWidth, 9, false) : [];

        const subjectLastOffset = 13 + Math.max(0, subjectLines.length - 1) * 12.5;
        const topicFirstOffset = subjectLastOffset + 12.5;
        const lastOffset = topicLines.length
            ? topicFirstOffset + (topicLines.length - 1) * 11.5
            : subjectLastOffset;
        const height = Math.max(34, lastOffset + 9);

        return {
            subject,
            subjectLines,
            topicLines,
            subjectLastOffset,
            topicFirstOffset,
            height,
            isPause: subject.toLowerCase().includes("pausa"),
            durationText: formatDuration(slot),
        };
    }

    function drawRow(page, slot, layout, y) {
        const start = new Date(slot.startDateTime);
        const end = new Date(slot.endDateTime);
        const timeText = `${formatTime(start)} – ${formatTime(end)}`;
        const timeColor = layout.isPause ? COLORS.muted : COLORS.primary;
        const subjectColor = layout.isPause ? COLORS.muted : COLORS.text;
        const contentX = MARGIN_X + 94;

        drawText(page, MARGIN_X, y + 13, timeText, {
            bold: true,
            size: 9,
            color: timeColor,
        });
        if (layout.durationText) {
            drawText(page, MARGIN_X, y + 26, layout.durationText, {
                size: 8,
                color: COLORS.muted,
            });
        }

        layout.subjectLines.forEach((line, index) => {
            drawText(page, contentX, y + 13 + index * 12.5, line, {
                bold: true,
                size: 10.5,
                color: subjectColor,
            });
        });
        layout.topicLines.forEach((line, index) => {
            drawText(page, contentX, y + layout.topicFirstOffset + index * 11.5, line, {
                size: 9,
                color: COLORS.muted,
            });
        });

        drawLine(page, MARGIN_X, y + layout.height, PAGE_W - MARGIN_X, y + layout.height, 0.5, COLORS.rule);
    }

    function latin1Bytes(text) {
        const bytes = new Uint8Array(text.length);
        for (let i = 0; i < text.length; i++) {
            bytes[i] = text.charCodeAt(i) & 0xff;
        }
        return bytes;
    }

    function asciiBytes(text) {
        return latin1Bytes(text);
    }

    function pdfDate(date) {
        return (
            "D:" +
            date.getFullYear() +
            pad2(date.getMonth() + 1) +
            pad2(date.getDate()) +
            pad2(date.getHours()) +
            pad2(date.getMinutes()) +
            pad2(date.getSeconds())
        );
    }

    function serializePdf(doc, generatedAt) {
        const objects = [null];
        const addObject = (body) => {
            objects.push(body);
            return objects.length - 1;
        };

        // Allocate catalog and page tree first so their references can be filled in.
        const catalogId = addObject(null);
        const pagesId = addObject(null);
        const fontRegularId = addObject(
            asciiBytes("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>")
        );
        const fontBoldId = addObject(
            asciiBytes("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>")
        );

        const pageIds = [];
        for (const page of doc.pages) {
            const content = latin1Bytes(page.ops.join("\n") + "\n");
            const contentId = addObject({ stream: content });
            const pageId = addObject(
                asciiBytes(
                    `<< /Type /Page /Parent ${pagesId} 0 R ` +
                    `/MediaBox [0 0 ${fmt(PAGE_W)} ${fmt(PAGE_H)}] ` +
                    `/Resources << /Font << /F1 ${fontRegularId} 0 R /F2 ${fontBoldId} 0 R >> >> ` +
                    `/Contents ${contentId} 0 R >>`
                )
            );
            pageIds.push(pageId);
        }

        objects[pagesId] = asciiBytes(
            `<< /Type /Pages /Kids [${pageIds.map((id) => `${id} 0 R`).join(" ")}] /Count ${pageIds.length} >>`
        );
        objects[catalogId] = asciiBytes(`<< /Type /Catalog /Pages ${pagesId} 0 R >>`);

        const infoId = addObject(
            latin1Bytes(
                `<< /Title (${pdfLiteral("Piano di studio")}) ` +
                `/Producer (${pdfLiteral("Piano di studio web client")}) ` +
                `/CreationDate (${pdfDate(generatedAt)}) >>`
            )
        );

        const parts = [];
        let offset = 0;
        const push = (data) => {
            const bytes = typeof data === "string" ? asciiBytes(data) : data;
            parts.push(bytes);
            offset += bytes.length;
        };

        push("%PDF-1.4\n");
        push(new Uint8Array([0x25, 0xe2, 0xe3, 0xcf, 0xd3, 0x0a]));

        const offsets = [0];
        for (let id = 1; id < objects.length; id++) {
            offsets[id] = offset;
            push(`${id} 0 obj\n`);
            const body = objects[id];
            if (body && body.stream) {
                push(`<< /Length ${body.stream.length} >>\nstream\n`);
                push(body.stream);
                push("\nendstream\n");
            } else {
                push(body);
                push("\n");
            }
            push("endobj\n");
        }

        const xrefOffset = offset;
        push(`xref\n0 ${objects.length}\n`);
        push("0000000000 65535 f \n");
        for (let id = 1; id < objects.length; id++) {
            push(`${String(offsets[id]).padStart(10, "0")} 00000 n \n`);
        }
        push(
            `trailer\n<< /Size ${objects.length} /Root ${catalogId} 0 R /Info ${infoId} 0 R >>\n` +
            `startxref\n${xrefOffset}\n%%EOF\n`
        );

        return new Blob(parts, { type: "application/pdf" });
    }

    function buildSchedulePdf(slots, options) {
        const opts = options || {};
        const generatedAt = opts.generatedAt instanceof Date ? opts.generatedAt : new Date();
        const groups = groupByDay(Array.isArray(slots) ? slots : []);
        const totalSlots = groups.reduce((sum, group) => sum + group.slots.length, 0);

        const doc = new PdfDocument();
        doc.newPage();
        let y = drawFirstPageHeader(doc.current, generatedAt, groups.length, totalSlots);

        if (groups.length === 0) {
            drawText(doc.current, MARGIN_X, y + 18, "Nessuno slot da mostrare.", {
                size: 11,
                color: COLORS.muted,
            });
        }

        groups.forEach((group, groupIndex) => {
            if (y + 32 + 36 > MAX_Y) {
                doc.newPage();
                y = drawRunningHeader(doc.current);
            }
            y = drawDayHeader(doc, group, y, false);

            group.slots.forEach((slot) => {
                const layout = prepareRow(slot);
                if (y + layout.height > MAX_Y) {
                    doc.newPage();
                    y = drawRunningHeader(doc.current);
                    y = drawDayHeader(doc, group, y, true);
                }
                drawRow(doc.current, slot, layout, y);
                y += layout.height;
            });

            if (groupIndex < groups.length - 1) {
                y += 12;
            }
        });

        doc.pages.forEach((page, index) => {
            drawFooter(page, index + 1, doc.pages.length);
        });

        return serializePdf(doc, generatedAt);
    }

    global.PianoStudioPdf = {
        buildSchedulePdf,
    };
})(typeof globalThis !== "undefined" ? globalThis : window);
