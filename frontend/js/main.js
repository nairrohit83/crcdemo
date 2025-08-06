/*
 * MIT License
 *
 * Copyright (c) 2025 Rohit Nair
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 * Author: Rohit Nair
 */
document.addEventListener('DOMContentLoaded', function () {
    // Render empty summary table on page load for consistent UI
    updateSummaryTable({});
    // --- WebSocket Connection Setup ---
    const socket = new WebSocket('ws://localhost:9002');

    // --- DOM Element References ---
    const startBtn = document.getElementById('start-btn');
    const stopBtn = document.getElementById('stop-btn');
    const resetBtn = document.getElementById('reset-btn');
    const logContainer = document.getElementById('log-container');
    const messageInput = document.getElementById('message-input');
    const algorithmSelect = document.getElementById('algorithm-select');
    const errorModelSelect = document.getElementById('error-model-select');
    const errorRateSlider = document.getElementById('error-rate-slider');
    const errorRateValue = document.getElementById('error-rate-value');

    // --- State Management ---
    let isRunning = false;
    // Frame history buffer (last 15 frames, error or not)
    const FRAME_HISTORY_SIZE = 15;
    let frameHistory = [];
    let frameCounter = 0;

    // --- Helper Functions ---
    function updateButtonState() {
        startBtn.disabled = isRunning;
        stopBtn.disabled = !isRunning;
    }

    function sendCommand(type, payload = {}) {
        if (socket.readyState === WebSocket.OPEN) {
            const command = { type, payload };
            socket.send(JSON.stringify(command));
        } else {
            console.error("WebSocket is not open. ReadyState: " + socket.readyState);
        }
    }

    function sendConfigUpdate() {
        const configPayload = {
            message: messageInput.value,
            algorithm: algorithmSelect.value,
            error_model: errorModelSelect.value,
            error_rate: parseInt(errorRateSlider.value, 10)
        };
        sendCommand('update_config', configPayload);
    }

    // --- Error Detection Summary Table ---
    function updateSummaryTable(summary) {
        const container = document.getElementById('summary-table-container');
        if (!container) return;
        // Create persistent scrollable div if not present
        let scrollDiv = container.querySelector('#summary-table-scroll');
        if (!scrollDiv) {
            scrollDiv = document.createElement('div');
            scrollDiv.id = 'summary-table-scroll';
            scrollDiv.style.maxHeight = '240px';
            scrollDiv.style.overflowY = 'auto';
            scrollDiv.style.borderRadius = '8px';
            scrollDiv.style.border = '1px solid #bcd';
            scrollDiv.style.boxShadow = '0 2px 8px #e6eaf3';
            container.innerHTML = '<div style="font-weight:bold;font-size:1.13em;margin-bottom:8px;color:#1a3a6b;letter-spacing:0.5px;">Error Detection Summary</div>';
            container.appendChild(scrollDiv);
        }
        // Only update the table inside the scrollable div
        const allAlgorithms = [
            'crc32',
            'crc16_modbus',
            'crc8_sae_j1850',
            'ip_header_checksum',
            'fletcher16',
            'summation_8bit'
        ];
        const allErrorModels = [
            'single_bit_flip',
            'burst_error',
            'truncated_frame',
            'giant_frame'
        ];
        let tableHtml = `<table class="stats-table" style="font-size:93%;table-layout:fixed;width:99.5%;background:#fafdff;font-family:inherit;">
        <thead style="position:sticky;top:0;background:#e6f0fa;z-index:2;font-family:inherit;">
        <tr>`;
        for (let i = 0; i <= allErrorModels.length; ++i) {
            if (i === 0) {
                tableHtml += `<th style="position:sticky;left:0;background:#e6f0fa;z-index:3;font-family:inherit;font-size:1em;">Algorithm</th>`;
            } else {
                tableHtml += `<th style="word-break:break-word;max-width:140px;font-family:inherit;font-size:1em;">${allErrorModels[i-1].replace(/_/g,' ')}</th>`;
            }
        }
        tableHtml += '</tr></thead><tbody>';
        for (const alg of allAlgorithms) {
            tableHtml += `<tr><td style="word-break:break-word;max-width:120px;font-family:inherit;font-size:1em;"><b>${alg}</b></td>`;
            for (const err of allErrorModels) {
                const s = (summary[alg] && summary[alg][err]) ? summary[alg][err] : {};
                // Defensive: fallback to zero for all stats
                const sent = Number.isFinite(s.sent) ? s.sent : 0;
                const injected = Number.isFinite(s.injected) ? s.injected : 0;
                const detected = Number.isFinite(s.detected) ? s.detected : 0;
                const undetected = Number.isFinite(s.undetected) ? s.undetected : 0;
                let rate = (injected > 0) ? (100 * detected / injected).toFixed(1) : '-';
                tableHtml += `<td style="word-break:break-word;max-width:140px;white-space:normal;padding:4px 2px;line-height:1.3;background:${injected>0?(rate>=95?'#e6ffe6':rate>=80?'#fffbe6':'#ffeaea'):'#fafdff'};font-family:inherit;font-size:1em;">Injected: <b>${injected}</b><br>Detected: <b>${detected}</b><br>Undetected: <b>${undetected}</b><br><span style='font-size:90%;color:#1a3a6b;'><b>Detection: ${rate}%</b></span></td>`;
            }
            tableHtml += '</tr>';
        }
        tableHtml += '</tbody></table>';
        scrollDiv.innerHTML = tableHtml;
    }

    // --- WebSocket Message Handler ---
    socket.onmessage = function (event) {
        let data;
        try {
            data = JSON.parse(event.data);
        } catch (e) {
            console.warn('JAVASCRIPT: Failed to parse message from backend:', event.data);
            return;
        }
        const { type, payload } = data;
        if (type === 'update') {
            if (!payload || typeof payload !== 'object' || !('stats' in payload) || !('log' in payload) || !('inspector' in payload)) {
                console.warn('JAVASCRIPT: Malformed update payload:', payload);
                return;
            }
            const { stats, log, inspector, summary } = payload;
            // Update stats
            document.getElementById('stat-sent').textContent = stats.sent;
            document.getElementById('stat-injected').textContent = stats.injected;
            document.getElementById('stat-received').textContent = stats.received;
            document.getElementById('stat-success').textContent = stats.success;
            document.getElementById('stat-detected').textContent = stats.detected;
            document.getElementById('stat-undetected').textContent = stats.undetected;

            // Add log entry
            const logEntry = document.createElement('div');
            logEntry.textContent = log.message;
            logEntry.classList.add('log-entry', `log-${log.status}`);
            logContainer.appendChild(logEntry);
            logContainer.scrollTop = logContainer.scrollHeight;

            // Frame history logic (record only error frames)
            frameCounter = stats.sent;
            if (log.status === 'detected' || log.status === 'undetected') {
                frameHistory.push({
                    frame: frameCounter,
                    original: inspector.original,
                    transmitted: inspector.transmitted,
                    received: inspector.received,
                    status: log.status,
                    message: log.message
                });
                if (frameHistory.length > FRAME_HISTORY_SIZE) {
                    frameHistory.shift();
                }
                updateFrameHistoryPanel();
            } else {
                updateFrameHistoryPanel();
            }
            // Update error detection summary table
            if (summary) updateSummaryTable(summary);
        } else if (type === 'error') {
            // Update stats if available
            let stats = payload.stats || {};
            document.getElementById('stat-sent').textContent = stats.sent || document.getElementById('stat-sent').textContent;
            document.getElementById('stat-injected').textContent = stats.injected || document.getElementById('stat-injected').textContent;
            document.getElementById('stat-received').textContent = stats.received || document.getElementById('stat-received').textContent;
            document.getElementById('stat-success').textContent = stats.success || document.getElementById('stat-success').textContent;
            document.getElementById('stat-detected').textContent = stats.detected || document.getElementById('stat-detected').textContent;
            document.getElementById('stat-undetected').textContent = stats.undetected || document.getElementById('stat-undetected').textContent;

            // Add error to live log
            const logEntry = document.createElement('div');
            logEntry.textContent = (payload.message || "Error") + (payload.details ? " (" + payload.details + ")" : "");
            logEntry.classList.add('log-entry', 'log-error');
            logContainer.appendChild(logEntry);
            logContainer.scrollTop = logContainer.scrollHeight;

            // Add error frame to history, show inspector/log if present
            let inspector = (payload.inspector || {});
            let logObj = (payload.log || {});
            frameHistory.push({
                frame: frameCounter + 1,
                original: inspector.original || "<<N/A>>",
                transmitted: inspector.transmitted || "<<N/A>>",
                received: inspector.received || "<<N/A>>",
                status: "error",
                message: (logObj.message ? logObj.message + " | " : "") + (payload.message || "Error") + (payload.details ? " (" + payload.details + ")" : "")
            });
            if (frameHistory.length > FRAME_HISTORY_SIZE) {
                frameHistory.shift();
            }
            updateFrameHistoryPanel();
        } else if (type === 'update_config') {
            if (!payload || typeof payload !== 'object') {
                console.warn('JAVASCRIPT: Malformed update_config payload:', payload);
                return;
            }
            messageInput.value = payload.message;
            algorithmSelect.value = payload.algorithm;
            errorModelSelect.value = payload.error_model;
            errorRateSlider.value = payload.error_rate;
            errorRateValue.textContent = payload.error_rate;
        } else if (type === 'reset_ack') {
            // Only reset stats counters to zero, do NOT clear logs or frame history
            document.getElementById('stat-sent').textContent = 0;
            document.getElementById('stat-injected').textContent = 0;
            document.getElementById('stat-received').textContent = 0;
            document.getElementById('stat-success').textContent = 0;
            document.getElementById('stat-detected').textContent = 0;
            document.getElementById('stat-undetected').textContent = 0;
            // Do not clear logContainer or frameHistory
            // updateFrameHistoryPanel(); // Optionally, keep as is
        } else {
            console.warn('JAVASCRIPT: Unknown message type from backend:', type, payload);
        }
    };

    // --- Utility: base64 decode to Uint8Array ---
    function base64ToBytes(b64) {
        try {
            const binStr = atob(b64);
            const bytes = new Uint8Array(binStr.length);
            for (let i = 0; i < binStr.length; ++i) bytes[i] = binStr.charCodeAt(i);
            return bytes;
        } catch (e) {
            return null;
        }
    }

    // --- Utility: breakdown for Ethernet-like frame ---
    function frameBreakdown(bytes, fcsLen = 4) {
        // [MAC][MAC][Ethertype][Payload][FCS]
        if (!bytes || bytes.length < 14 + fcsLen) return null;
        const dest_mac = bytes.slice(0, 6);
        const src_mac = bytes.slice(6, 12);
        const ethertype = bytes.slice(12, 14);
        const payload = bytes.slice(14, bytes.length - fcsLen);
        const fcs = bytes.slice(bytes.length - fcsLen);
        return { dest_mac, src_mac, ethertype, payload, fcs };
    }

    // --- Utility: hex string for byte array ---
    function hexStr(bytes) {
        if (!bytes) return '';
        return Array.from(bytes).map(b => b.toString(16).padStart(2, '0')).join(' ');
    }

    // --- Frame History Panel Update ---
    function updateFrameHistoryPanel() {
        const list = document.getElementById('frame-history-list');
        if (!list) return;
        list.innerHTML = '';
        frameHistory.slice().reverse().forEach(entry => {
            const card = document.createElement('div');
            card.className = 'frame-card';
            card.style.border = '1px solid #ccc';
            card.style.borderRadius = '6px';
            card.style.margin = '8px 0';
            card.style.padding = '8px';
            card.style.background = entry.status === 'detected' ? '#ffeaea' : (entry.status === 'undetected' ? '#fffbe6' : '#f6f6f6');

            // Inspector fields: decode base64, show length and breakdown
            function renderInspectorField(label, b64, fcsLen = 4) {
                let html = `<b>${label}:</b><br>`;
                if (!b64 || b64 === '<<N/A>>') {
                    html += `<span style='color:#888;'>&lt;N/A&gt;</span>`;
                    return html;
                }
                const bytes = base64ToBytes(b64);
                if (!bytes) {
                    html += `<span style='color:#d00;'>Invalid base64</span>`;
                    return html;
                }
                html += `<span style='font-size:90%;color:#555;'>[${bytes.length} bytes]</span> `;
                const breakdown = frameBreakdown(bytes, fcsLen);
                if (breakdown) {
                    html += `<span style='font-size:90%;color:#888;'>(Header: 14, Payload: ${breakdown.payload.length}, FCS: ${breakdown.fcs.length})</span>`;
                }
                html += `<br><textarea readonly style="width:100%;height:2.5em;">${b64}</textarea>`;
                // Optionally, add hex dump or hybrid view here
                return html;
            }

            card.innerHTML = `
                <strong>Frame #${entry.frame}</strong> <span style="float:right;font-weight:bold;color:${entry.status==='detected'?'#d00':entry.status==='undetected'?'#e6a700':'#888'}">${entry.status}</span><br>
                <div style="margin-top:4px;">${renderInspectorField('Original', entry.original)}</div>
                <div style="margin-top:4px;">${renderInspectorField('Transmitted', entry.transmitted)}</div>
                <div style="margin-top:4px;">${renderInspectorField('Received', entry.received)}</div>
                <div style="margin-top:4px;"><b>Details:</b> ${entry.message}</div>
            `;
            list.appendChild(card);
        });
    }

    // --- UI Event Listeners ---
    startBtn.addEventListener('click', function () {
        isRunning = true;
        updateButtonState();
        sendCommand('start');
    });

    stopBtn.addEventListener('click', function () {
        isRunning = false;
        updateButtonState();
        sendCommand('stop');
    });

    resetBtn.addEventListener('click', function () {
        // Do not forcibly set isRunning or update button state; let backend control state
        sendCommand('reset_stats');
        // Reset dropdowns and slider to default values (first option/initial value)
        algorithmSelect.selectedIndex = 0;
        errorModelSelect.selectedIndex = 0;
        errorRateSlider.value = 10; // Default value, adjust if needed
        errorRateValue.textContent = errorRateSlider.value;
        // Optionally, update the UI to reflect the reset
        sendConfigUpdate();
    });

    messageInput.addEventListener('change', sendConfigUpdate);
    algorithmSelect.addEventListener('change', sendConfigUpdate);
    errorModelSelect.addEventListener('change', sendConfigUpdate);
    errorRateSlider.addEventListener('input', function () {
        errorRateValue.textContent = errorRateSlider.value;
        sendConfigUpdate();
    });

    // Initial UI state
    updateButtonState();
    errorRateValue.textContent = errorRateSlider.value;
});