"""Check the standard paired NRO launcher run, including service shutdown."""
import argparse
import hashlib
import json
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify(folder, apps, fixtures=False):
    rt = folder / 'runtime'
    report = json.loads((folder / 'report.json').read_text())
    status = json.loads((rt / 'result.json').read_text())
    pair = json.loads((rt / 'launcher-pair.json').read_text())
    require(report['inputsStable'] is True and report['exitCode'] == 0 and
            report['timedOut'] is False and report['supervisorInterruptSignal'] is None
            and not report['terminationActions'] and report['result'] == status,
            "incomplete host run")
    build_file = Path(report['buildReport'])
    build = json.loads(build_file.read_text())
    require(build['built'] is True and build['elfSha256'] == report['elfSha256']
            and len(build['guestInputs']) == len(apps) == 2, "launcher build mismatch")
    digests = []
    for side, app in zip(('left', 'right'), apps):
        guest = build_file.parent / ('app-' + side + '.nro')
        expected = build['guestInputs'][str(guest)]
        for path in (guest, app):
            with path.open('rb') as f:
                require(hashlib.file_digest(f, 'sha256').hexdigest() == expected,
                        side + ' application changed')
        digests.append(expected)
    require(status['scope'] == 'linux-qemu-single-host-process-two-nro-guests'
            and status['consoleExecuted'] is False and status['cpuStopped'] is False
            and status.get('standardDeadlineTest', True) is True
            and not status.get('hostOnlyExtendedDeadlineSeconds')
            and pair['firstFrameDeadlineSeconds'] == 30
            and pair.get('firstFrameLimitSeconds') == 300, "wrong controller or deadline")
    for key in ('realNro', 'launcherSessionLoop', 'launcherVulkanCallsSimulated',
                'separateCoreOwnerThreads', 'rendererEnabled', 'coreOwnersJoined',
                'normalShutdownCompleted'):
        require(status[key] is True, key)
    require(status['offscreenInstancesCreated'] == status['offscreenInstancesReleased']
            == status['simultaneousOffscreenInstances'] == 2, "renderer lifetime")
    trace = (folder / 'stderr.log').read_text(errors='replace').splitlines()
    for slot in (0, 1):
        require(trace.count('IZ2S_SPLIT_CLOSED slot=' + str(slot)) == 1,
                "missing or duplicate close")
    log = (rt / 'user/log/citron_log.txt').read_text(errors='replace')
    require(log.strip() and 'Failed to acknowledge interrupt on shutdown' not in log
            and 'Split interrupt unavailable' not in log, "missing log or interrupt failure")
    require(status['bothRunning'] is True and status['runtimeStartedMask'] == 3 and
            status['preparationTimeoutMask'] == status['frameTimeoutMask'] == 0 and
            status['launcherResult'] == pair['launcherResult'] == 0 and
            pair['firstFrameMask'] == pair['refreshMask'] == 3 and
            pair['jointPresentation'] > 0 and len(status['readbacks']) == 2 and
            all(type(n) is int and n >= 2 for n in status['readbacks']),
            "missing joint presentation or later upload")
    if fixtures:
        receipts = json.loads((rt / 'fixture-status.json').read_text())
        require(receipts['guestError'] is False and receipts['guestTeardown'] == [True, True]
                and 'OutputDebugString: VI2 line ' not in log
                and all(log.count(f'OutputDebugString: Split fixture {i} teardown complete') == 1
                        for i in (1, 2)), 'guest teardown not confirmed')
    return dict(scope='QEMU launcher uploads and shutdown only', sha256=digests,
                guestTeardownChecked=fixtures, jointPresentation=pair['jointPresentation'],
                readbacks=status['readbacks'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('apps', type=Path, nargs=2)
    parser.add_argument('--fixtures', action='store_true')
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.folder, args.apps, args.fixtures), indent=2))
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.exit(1, "Unconfirmed launcher run: " + str(exc) + "\n")
