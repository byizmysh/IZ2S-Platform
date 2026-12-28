'use strict';
const assert = require('node:assert/strict');
const {createConsoleFrame} = require('../src/core/console-frame.cjs');

function applyConsoleTheme(source, {phase} = {}) {
  assert(['INITIAL BOOT', 'LOAD GAME'].includes(phase), 'Unknown console phase');
  const banner = 'await log("IZ2s 0.3.2 by IZMYSH");';
  assert.equal(source.split(banner).length, 2, 'Loader banner is missing or ambiguous');
  source = source.replace(banner, 'await log("IZCIV by IZMYSH");');
  const startMarker = '    window.log = function lazyLog';
  const endMarker = '    function sleep(ms)';
  const start = source.indexOf(startMarker), end = source.indexOf(endMarker, start);
  assert(start >= 0 && end > start && source.indexOf(startMarker, start + 1) < 0,
    'Loader console section is missing or ambiguous');
  let logger = source.slice(start, end);
  function replaceOnce(before, after) {
    assert.equal(logger.split(before).length, 2, 'Loader presentation anchor is ambiguous');
    logger = logger.replace(before, after);
  }
  const node = phase === 'INITIAL BOOT' ? 'pre' : 'output';
  replaceOnce('        document.body.appendChild(' + node + ');',
    '        var consoleFrame = createConsoleFrame(document, window, ' + node + ', ' + JSON.stringify({phase}) + ');');
  if (phase === 'INITIAL BOOT') {
    replaceOnce('                pre.textContent = lines.join(\'\\n\');',
      '                pre.textContent = lines.join(\'\\n\');\n                consoleFrame.append(msg);');
  } else {
    // The frame owns the output's parent. Keeping the original isConnected
    // fallback can move it behind the frame in the embedded game DOM.
    replaceOnce('        function ensureOutput() {\n            if (!output.isConnected && document.body) document.body.appendChild(output);\n        }',
      '        function ensureOutput() {\n            consoleFrame.ensure();\n        }');
    replaceOnce('            var timestamp = formatTimestamp(new Date());',
      '            consoleFrame.append(msg);\n            var timestamp = formatTimestamp(new Date());');
  }
  return source.slice(0, start) + createConsoleFrame.toString() + '\n' + logger + source.slice(end);
}

module.exports = {applyConsoleTheme};
