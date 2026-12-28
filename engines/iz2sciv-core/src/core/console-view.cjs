// Shared, dependency-free presentation for both Switch entry paths.
// These functions are also serialized into the original loader at build time.
function createConsoleView(document, hostWindow, options) {
    options = options || {};
    var lines = [], phase = options.phase || 'LOAD GAME', completed = false;
    function element(tag, className, text) {
        var node = document.createElement(tag);
        node.className = className;
        if (text !== undefined) node.textContent = text;
        return node;
    }
    var root = element('section', 'izciv-console');
    root.setAttribute('aria-label', 'IZCIV console');
    root.setAttribute('data-state', 'working');
    var style = element('style', '', `
.izciv-console{position:fixed;top:0;right:0;bottom:0;left:0;z-index:2147483647;box-sizing:border-box;display:flex;flex-direction:column;padding:32px 42px 24px;background:#0b0e0d;color:#dce4df;font-family:Consolas,'Liberation Mono',monospace;font-size:17px;line-height:1.55;text-align:left;overflow:hidden;color-scheme:dark}
.izciv-console *{box-sizing:border-box;font-family:monospace!important;font-style:normal;font-weight:400}
.izciv-header{display:flex;align-items:center;justify-content:space-between;padding-bottom:22px;flex-shrink:0}
.izciv-kicker{font-size:10px;letter-spacing:2.5px;color:#8c9c93;margin-bottom:8px}
.izciv-title{font-size:42px;line-height:1.2;letter-spacing:0;color:#f0f5f1;white-space:nowrap}
.izciv-author{text-align:right;font-size:18px;color:#b9ef86;white-space:nowrap;letter-spacing:0;font-weight:400;margin-left:24px}
.izciv-status{display:flex;justify-content:space-between;align-items:center;border-top:1px solid #354337;border-bottom:1px solid #26322b;padding:10px 0;flex-shrink:0}
.izciv-phase{color:#b9ef86;font-size:12px;letter-spacing:1.6px;white-space:nowrap}
.izciv-badge{color:#a6b1aa;font-size:11px;letter-spacing:1px;margin-left:16px}
.izciv-log-heading{display:flex;padding:17px 0 9px;color:#7a8b80;font-size:10px;letter-spacing:1.5px;flex-shrink:0}
.izciv-log-heading span:first-child{width:114px;flex-shrink:0}
.izciv-output{flex:1;min-height:0;overflow-y:auto;overflow-x:hidden;overscroll-behavior:contain;scrollbar-width:thin;scrollbar-color:#354337 transparent;padding:0 0 12px}
.izciv-output::-webkit-scrollbar{width:3px}.izciv-output::-webkit-scrollbar-thumb{background:#354337}
.izciv-row{display:flex;align-items:baseline;padding:4px 0;min-width:0}
.izciv-stamp{flex:0 0 100px;margin-right:14px;color:#819388;font-size:12px;line-height:1.5;white-space:nowrap;font-variant-numeric:tabular-nums;user-select:none}
.izciv-content{white-space:pre-wrap;overflow-wrap:break-word;word-break:break-word;min-width:0;color:#ced8d1}
.izciv-row[data-tone=accent] .izciv-content{color:#b9ef86}
.izciv-row[data-tone=error] .izciv-content{color:#e6b781}
.izciv-row[data-tone=muted] .izciv-content{color:#90a197}
.izciv-footer{border-top:1px solid #354337;padding-top:16px;flex-shrink:0}
.izciv-progress{display:flex;align-items:center;min-height:44px}
.izciv-spinner{display:block;flex:0 0 24px;width:24px;height:24px;border:2px solid #31412f;border-top-color:#b9ef86;border-radius:50%;margin-right:16px;animation:izciv-spin 1s linear infinite}
@keyframes izciv-spin{to{transform:rotate(360deg)}}
.izciv-stage-caption{color:#8c9c93;font-size:10px;letter-spacing:1.5px;margin-bottom:3px}
.izciv-status-text{font-size:18px;line-height:1.4;color:#b9ef86;overflow-wrap:break-word}
.izciv-next{display:none;margin-top:12px;padding-top:12px;border-top:1px solid #26322b}
.izciv-next-line{font-size:22px;line-height:1.5;color:#f0f5f1;overflow-wrap:break-word}
.izciv-console[data-state=stopped] .izciv-spinner{animation:none;border-color:#e6b781}
.izciv-console[data-state=stopped] .izciv-status-text,.izciv-console[data-state=stopped] .izciv-badge{color:#e6b781}
.izciv-console[data-state=complete] .izciv-spinner{animation:none;border-color:#b9ef86;background:#b9ef86}
.izciv-console[data-state=complete] .izciv-badge{color:#b9ef86}
@media(min-width:1600px){.izciv-console{padding:48px 64px 32px;font-size:22px}.izciv-title{font-size:56px}.izciv-kicker,.izciv-log-heading{font-size:13px}.izciv-author{font-size:24px}.izciv-phase{font-size:16px}.izciv-badge{font-size:15px}.izciv-stamp{flex-basis:134px;font-size:16px}.izciv-log-heading span:first-child{width:148px}.izciv-row{padding:6px 0}.izciv-status-text{font-size:24px}.izciv-next-line{font-size:28px}.izciv-stage-caption{font-size:12px}.izciv-spinner{flex-basis:30px;width:30px;height:30px}}
@media(max-width:700px){.izciv-console{padding:20px 20px 16px;font-size:14px}.izciv-header{padding-bottom:16px}.izciv-title{font-size:30px}.izciv-kicker{font-size:8px;letter-spacing:1px}.izciv-author{font-size:12px;margin-left:14px}.izciv-phase{font-size:10px;letter-spacing:.8px}.izciv-badge{font-size:9px}.izciv-stamp{flex-basis:83px;font-size:10px;margin-right:10px}.izciv-log-heading span:first-child{width:93px}.izciv-footer{padding-top:10px}.izciv-status-text{font-size:15px}.izciv-next-line{font-size:16px}.izciv-stage-caption{font-size:9px}.izciv-spinner{margin-right:12px}}
@media(max-width:450px){.izciv-header{display:block}.izciv-author{text-align:left;margin:8px 0 0}.izciv-next-line{font-size:15px}}
@media(max-height:500px){.izciv-console{padding-top:12px;padding-bottom:12px}.izciv-header{padding-bottom:10px}.izciv-title{font-size:28px}.izciv-kicker{margin-bottom:4px}.izciv-log-heading{padding-top:8px;padding-bottom:6px}.izciv-status{padding:7px 0}.izciv-progress{min-height:30px}.izciv-next{margin-top:7px;padding-top:7px}.izciv-next-line{font-size:14px;line-height:1.4}.izciv-status-text{font-size:14px}}
@media(prefers-reduced-motion:reduce){.izciv-spinner{animation:none}}
`);
    root.appendChild(style);
    var header = element('div', 'izciv-header');
    var identity = element('div', '');
    identity.appendChild(element('div', 'izciv-kicker', 'CIVILIZATION VII / CONSOLE LOADER'));
    identity.appendChild(element('div', 'izciv-title', 'IZCIV'));
    header.appendChild(identity);
    var author = element('div', 'izciv-author', 'Created by IZMYSH');
    header.appendChild(author);
    root.appendChild(header);
    var status = element('div', 'izciv-status');
    var phaseLabel = element('span', 'izciv-phase');
    status.appendChild(phaseLabel);
    var badge = element('span', 'izciv-badge', 'RUNNING');
    status.appendChild(badge);
    root.appendChild(status);
    var columns = element('div', 'izciv-log-heading');
    columns.setAttribute('aria-hidden', 'true');
    columns.appendChild(element('span', '', 'TIME'));
    columns.appendChild(element('span', '', 'SESSION OUTPUT'));
    root.appendChild(columns);
    var output = element('div', 'izciv-output');
    output.setAttribute('role', 'log');
    output.setAttribute('aria-label', 'IZCIV session log');
    root.appendChild(output);
    var footer = element('div', 'izciv-footer');
    var progress = element('div', 'izciv-progress');
    var spinner = element('span', 'izciv-spinner');
    spinner.setAttribute('aria-hidden', 'true');
    progress.appendChild(spinner);
    var progressText = element('div', '');
    var stageCaption = element('div', 'izciv-stage-caption', 'CURRENT STAGE');
    progressText.appendChild(stageCaption);
    var statusText = element('div', 'izciv-status-text', 'INITIALIZING');
    progressText.appendChild(statusText);
    progress.appendChild(progressText);
    footer.appendChild(progress);
    var next = element('div', 'izciv-next');
    next.setAttribute('role', 'status');
    var nextFirst = element('div', 'izciv-next-line');
    var nextSecond = element('div', 'izciv-next-line');
    next.appendChild(nextFirst);
    next.appendChild(nextSecond);
    footer.appendChild(next);
    root.appendChild(footer);
    function ensureOutput() {
        if (!root.isConnected && document.body) document.body.appendChild(root);
    }
    function setPhase(value) {
        phase = value;
        phaseLabel.textContent = (phase === 'INITIAL BOOT' ? '01' : '02') + ' / ' + phase;
    }
    function setStatus(label, state) {
        // A final verified outcome survives generic receiver logs and clears.
        if (completed) return;
        statusText.textContent = label;
        root.setAttribute('data-state', state || 'working');
        badge.textContent = state === 'complete' ? 'COMPLETE' :
            state === 'stopped' ? 'STOPPED' : state === 'ready' ? 'WAITING' : 'RUNNING';
    }
    function showNextStep(installed) {
        setStatus(installed ? 'SAVE INSTALLED' : 'IZCIV IS READY', 'complete');
        completed = true;
        stageCaption.textContent = 'NEXT STEP';
        nextFirst.textContent = 'Press HOME and close Civilization VII.';
        nextSecond.textContent = installed
            ? 'Open Civilization VII again, then select Load Game.'
            : 'Hold R (right bumper) + press A to open a Switch 2 game.';
        next.style.display = 'block';
    }
    function append(message) {
        ensureOutput();
        var date = new Date();
        function pad(value, size) { return String(value).padStart(size, '0'); }
        var timestamp = pad(date.getHours(), 2) + ':' + pad(date.getMinutes(), 2) + ':' +
            pad(date.getSeconds(), 2) + '.' + pad(date.getMilliseconds(), 3);
        String(message).replace(/\r\n?/g, '\n').split('\n').slice(-100).forEach(function(line) {
            var row = element('div', 'izciv-row');
            var error = /(?:failed|unsafe|did not finish|restart the game to retry|EXCEPTION|ERROR|Error in payload)/i.test(line);
            var accent = /(?:ATTEMPT \d|CANARY FLIPPED|^IZCIV |^You just|CORE IS RUNNING|Executed successfully)/.test(line);
            row.setAttribute('data-tone', error ? 'error' : accent ? 'accent' : /^Thanks to |^Payload compatibility/.test(line) ? 'muted' : 'normal');
            row.appendChild(element('span', 'izciv-stamp', timestamp));
            row.appendChild(element('span', 'izciv-content', line || '\u00a0'));
            output.appendChild(row);
            lines.push(row);
            while (lines.length > 100) output.removeChild(lines.shift());
            if (phase === 'INITIAL BOOT' &&
                line === 'Installed. Restart the game, then open Load Game menu.')
                showNextStep(true);
            else if (phase === 'LOAD GAME' &&
                line === 'IZ2SCiv: === IZ2S CORE IS RUNNING ===')
                showNextStep(false);
            else if (/Canary workers did not finish|Canary health check failed|another attempt is unsafe|filesystem access unavailable|^Installation failed:|^EXCEPTION:|^PAYLOAD ERROR:|Error in payload:|FAILED at stage/i.test(line))
                setStatus('STOPPED / SEE LOG', 'stopped');
            else if (/Awaiting payload at /.test(line)) setStatus('READY / WAITING FOR PC', 'ready');
            else if (/^Executing payload\.\.\.$/.test(line)) setStatus('EXECUTING PAYLOAD');
            else if (/^network down - waiting for network/.test(line)) setStatus('WAITING FOR NETWORK', 'ready');
            else if (/^Executed successfully$/.test(line)) setStatus('WAITING FOR NEXT STEP', 'ready');
            else if (/^(?:Template|Bootstrap) \d+\/\d+ received\.$/.test(line))
                setStatus('RECEIVING ' + line.replace(' received.', '').toUpperCase());
            else if (line === 'Installing...') setStatus('INSTALLING SAVE');
            else if (line === 'Verifying staged save...') setStatus('VERIFYING SAVE DATA');
            else if (line === 'Verifying installed save...') setStatus('VERIFYING INSTALLED SAVE');
            else if (/Checking the canary window/.test(line)) setStatus('CHECKING CANARY WINDOW');
            else if (/ATTEMPT \d/.test(line)) setStatus('ATTEMPT ' + line.match(/ATTEMPT (\d+)/)[1]);
            else if (/Preparing file-system/.test(line)) setStatus('PREPARING FILE SYSTEM');
            else if (/Preparing workers/.test(line)) setStatus('PREPARING WORKERS');
            else if (/--- stage: /.test(line)) setStatus(line.split('--- stage: ')[1].toUpperCase());
            else if (/Got stable rw|ROP setup finished/.test(line)) setStatus('PREPARING RUNTIME');
            else if (/CANARY FLIPPED/.test(line)) setStatus('CANARY VERIFIED');
        });
        output.scrollTop = output.scrollHeight;
    }
    function clear() {
        ensureOutput();
        lines.length = 0;
        output.textContent = '';
        output.scrollTop = 0;
    }
    setPhase(phase);
    ensureOutput();
    return {root: root, output: output, append: append, clear: clear,
        setPhase: setPhase, setStatus: setStatus};
}

function createConsoleLogger(document, hostWindow, options) {
    var view = createConsoleView(document, hostWindow, options);
    var displayWait = null;
    function waitForDisplayFrame() {
        if (displayWait) return displayWait;
        var resolveWait;
        displayWait = new Promise(function(resolve) { resolveWait = resolve; });
        var current = displayWait, frame = null, timer = null, finished = false;
        function finish() {
            if (finished) return;
            finished = true;
            clearTimeout(timer);
            if (frame !== null && typeof hostWindow.cancelAnimationFrame === 'function')
                hostWindow.cancelAnimationFrame(frame);
            displayWait = null;
            resolveWait();
        }
        // Preserve the existing paint fallback. Animation adds no JS timers.
        timer = setTimeout(finish, 50);
        try {
            if (typeof hostWindow.requestAnimationFrame === 'function')
                frame = hostWindow.requestAnimationFrame(finish);
        } catch (_) { /* the bounded timer still yields */ }
        return current;
    }
    function log(message) {
        view.append(message);
        return waitForDisplayFrame();
    }
    log.clear = function() { view.clear(); return waitForDisplayFrame(); };
    log.displayPaced = true;
    log.view = view;
    return log;
}

module.exports = {createConsoleView, createConsoleLogger};
