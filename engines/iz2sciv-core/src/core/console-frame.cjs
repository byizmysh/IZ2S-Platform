// Header and footer from fast11; the release 0.5.0 logger owns the output and timing.
function createConsoleFrame(document, hostWindow, output, options) {
    var phase = options.phase, completed = false;
    function element(tag, className, text) {
        var node = document.createElement(tag);
        node.className = className;
        if (text !== undefined) node.textContent = text;
        return node;
    }
    var root = element('section', 'izciv-frame');
    root.setAttribute('aria-label', 'IZCIV console');
    root.setAttribute('data-state', 'working');
    var style = element('style', '', `
.izciv-frame{position:fixed;top:0;right:0;bottom:0;left:0;z-index:2147483647;box-sizing:border-box;display:flex;flex-direction:column;padding:32px 42px 24px;background:#0b0e0d;color:#dce4df;font-family:Consolas,'Liberation Mono',monospace;text-align:left;overflow:hidden;color-scheme:dark}
.izciv-frame-header,.izciv-frame-status,.izciv-frame-footer{box-sizing:border-box;flex-shrink:0;font-family:monospace;font-style:normal;font-weight:400}
.izciv-frame-header{display:flex;align-items:center;justify-content:space-between;padding-bottom:22px}
.izciv-frame-kicker{font-size:10px;letter-spacing:2.5px;color:#8c9c93;margin-bottom:8px}
.izciv-frame-title{font-size:42px;line-height:1.2;color:#f0f5f1;white-space:nowrap}
.izciv-frame-author{text-align:right;font-size:18px;color:#b9ef86;white-space:nowrap;margin-left:24px}
.izciv-frame-status{display:flex;justify-content:space-between;align-items:center;border-top:1px solid #354337;border-bottom:1px solid #26322b;padding:10px 0}
.izciv-frame-phase{color:#b9ef86;font-size:12px;letter-spacing:1.6px;white-space:nowrap}
.izciv-frame-badge{color:#a6b1aa;font-size:11px;letter-spacing:1px;margin-left:16px}
.izciv-frame-output{position:relative;flex:1 1 0;min-height:0;min-width:0;overflow:hidden}
.izciv-frame-footer{position:relative;border-top:1px solid #354337;margin-top:8px;padding-top:16px;background:#0b0e0d}
.izciv-frame-progress{display:flex;align-items:center;min-height:44px}
.izciv-frame-spinner{display:block;box-sizing:border-box;flex:0 0 24px;width:24px;height:24px;border:2px solid #31412f;border-top-color:#b9ef86;border-radius:50%;margin-right:16px;animation:izciv-frame-spin 1s linear infinite}
@keyframes izciv-frame-spin{to{transform:rotate(360deg)}}
.izciv-frame-caption{color:#8c9c93;font-size:10px;letter-spacing:1.5px;margin-bottom:3px}
.izciv-frame-text{font-size:18px;line-height:1.4;color:#b9ef86;overflow-wrap:break-word}
.izciv-frame-next{display:none;margin-top:12px;padding-top:12px;border-top:1px solid #26322b}
.izciv-frame-next-line{font-size:22px;line-height:1.5;color:#f0f5f1;overflow-wrap:break-word}
.izciv-frame[data-state=stopped] .izciv-frame-spinner{animation:none;border-color:#e6b781}
.izciv-frame[data-state=stopped] .izciv-frame-text,.izciv-frame[data-state=stopped] .izciv-frame-badge{color:#e6b781}
.izciv-frame[data-state=complete] .izciv-frame-spinner{animation:none;border-color:#b9ef86;background:#b9ef86}
.izciv-frame[data-state=complete] .izciv-frame-badge{color:#b9ef86}
@media(min-width:1600px){.izciv-frame{padding:48px 64px 32px}.izciv-frame-title{font-size:56px}.izciv-frame-kicker{font-size:13px}.izciv-frame-author{font-size:24px}.izciv-frame-phase{font-size:16px}.izciv-frame-badge{font-size:15px}.izciv-frame-text{font-size:24px}.izciv-frame-next-line{font-size:28px}.izciv-frame-caption{font-size:12px}.izciv-frame-spinner{flex-basis:30px;width:30px;height:30px}}
@media(max-width:700px){.izciv-frame{padding:20px 20px 16px}.izciv-frame-header{padding-bottom:16px}.izciv-frame-title{font-size:30px}.izciv-frame-kicker{font-size:8px;letter-spacing:1px}.izciv-frame-author{font-size:12px;margin-left:14px}.izciv-frame-phase{font-size:10px;letter-spacing:.8px}.izciv-frame-badge{font-size:9px}.izciv-frame-footer{padding-top:10px}.izciv-frame-text{font-size:15px}.izciv-frame-next-line{font-size:16px}.izciv-frame-caption{font-size:9px}.izciv-frame-spinner{margin-right:12px}}
@media(max-width:450px){.izciv-frame-header{display:block}.izciv-frame-author{text-align:left;margin:8px 0 0}.izciv-frame-next-line{font-size:15px}}
@media(max-height:500px){.izciv-frame{padding-top:12px;padding-bottom:12px}.izciv-frame-header{padding-bottom:10px}.izciv-frame-title{font-size:28px}.izciv-frame-kicker{margin-bottom:4px}.izciv-frame-status{padding:7px 0}.izciv-frame-progress{min-height:30px}.izciv-frame-next{margin-top:7px;padding-top:7px}.izciv-frame-next-line{font-size:14px;line-height:1.4}.izciv-frame-text{font-size:14px}}
@media(prefers-reduced-motion:reduce){.izciv-frame-spinner{animation:none}}
`);
    root.appendChild(style);
    var header = element('div', 'izciv-frame-header');
    var identity = element('div', '');
    identity.appendChild(element('div', 'izciv-frame-kicker', 'CIVILIZATION VII / CONSOLE LOADER'));
    identity.appendChild(element('div', 'izciv-frame-title', 'IZCIV'));
    header.appendChild(identity);
    header.appendChild(element('div', 'izciv-frame-author', 'Created by IZMYSH'));
    root.appendChild(header);
    var status = element('div', 'izciv-frame-status');
    status.appendChild(element('span', 'izciv-frame-phase', (phase === 'INITIAL BOOT' ? '01' : '02') + ' / ' + phase));
    var badge = element('span', 'izciv-frame-badge', 'RUNNING');
    status.appendChild(badge);
    root.appendChild(status);
    // Let CSS allocate the log area. The game UI can return zero rectangles
    // before its first paint; measuring once here permanently hid both logs.
    var viewport = element('div', 'izciv-frame-output');
    Object.assign(output.style, {position:'absolute', top:'0', right:'0', bottom:'0', left:'0', width:'100%', height:'100%', boxSizing:'border-box', zIndex:'auto'});
    viewport.appendChild(output);
    root.appendChild(viewport);
    var footer = element('div', 'izciv-frame-footer');
    var progress = element('div', 'izciv-frame-progress');
    var spinner = element('span', 'izciv-frame-spinner');
    spinner.setAttribute('aria-hidden', 'true');
    progress.appendChild(spinner);
    var progressText = element('div', '');
    var caption = element('div', 'izciv-frame-caption', 'CURRENT STAGE');
    var statusText = element('div', 'izciv-frame-text', 'INITIALIZING');
    progressText.appendChild(caption);
    progressText.appendChild(statusText);
    progress.appendChild(progressText);
    footer.appendChild(progress);
    var next = element('div', 'izciv-frame-next');
    next.setAttribute('role', 'status');
    var nextFirst = element('div', 'izciv-frame-next-line', phase === 'INITIAL BOOT' ? 'Fully restart the console after installing the save.' : 'Press HOME and close Civilization VII with X.');
    var nextSecond = element('div', 'izciv-frame-next-line', phase === 'INITIAL BOOT' ? 'Open Civilization VII again, then select Load Game.' : 'Hold R while launching a supported Switch 1 or Switch 2 game.');
    next.appendChild(nextFirst);
    next.appendChild(nextSecond);
    footer.appendChild(next);
    root.appendChild(footer);
    function ensure() {
        if (output.parentNode !== viewport) viewport.appendChild(output);
        // parentNode also works in embedded DOMs without Node.isConnected.
        if (document.body && root.parentNode !== document.body) document.body.appendChild(root);
    }
    function setStatus(label, state) {
        if (completed) return;
        statusText.textContent = label;
        root.setAttribute('data-state', state || 'working');
        badge.textContent = state === 'complete' ? 'COMPLETE' : state === 'stopped' ? 'STOPPED' : state === 'ready' ? 'WAITING' : 'RUNNING';
    }
    function showNextStep(installed) {
        setStatus(installed ? 'SAVE INSTALLED' : 'KAIHEN IS RUNNING', 'complete');
        completed = true;
        caption.textContent = 'NEXT STEP';
        next.style.display = 'block';
    }
    function append(message) {
        ensure();
        String(message).replace(/\r\n?/g, '\n').split('\n').forEach(function(line) {
            if (phase === 'INITIAL BOOT' && line === 'Installed. Restart the game, then open Load Game menu.') showNextStep(true);
            else if (phase === 'LOAD GAME' && (line === 'IZ2SCiv: === KAIHEN IS RUNNING ===' || line === 'IZ2SCiv: === IZ2S CORE IS RUNNING ===')) showNextStep(false);
            else if (/Canary workers did not finish|Canary health check failed|another attempt is unsafe|filesystem access unavailable|^Installation failed:|^EXCEPTION:|^PAYLOAD ERROR:|Error in payload:|FAILED at stage/i.test(line)) setStatus('STOPPED / SEE LOG', 'stopped');
            else if (/Awaiting payload at /.test(line)) setStatus('READY / WAITING FOR PC', 'ready');
            else if (/^Executing payload\.\.\.$/.test(line)) setStatus('EXECUTING PAYLOAD');
            else if (/^network down - waiting for network/.test(line)) setStatus('WAITING FOR NETWORK', 'ready');
            else if (/^Executed successfully$/.test(line)) setStatus('WAITING FOR NEXT STEP', 'ready');
            else if (/^(?:Template|Bootstrap) \d+\/\d+ received\.$/.test(line)) setStatus('RECEIVING ' + line.replace(' received.', '').toUpperCase());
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
        if (phase === 'INITIAL BOOT') output.scrollTop = output.scrollHeight;
    }
    ensure();
    return {root:root, append:append, ensure:ensure};
}

module.exports = {createConsoleFrame};
