"""Bounded, explicit Kaihen INI editing; preserves unrelated settings/comments."""
import re

MAX_SIZE = 0x4000
BUTTONS = ('A', 'B', 'X', 'Y', 'LS', 'RS', 'L', 'R', 'ZL', 'ZR', 'PLUS', 'MINUS',
           'DLEFT', 'DUP', 'DRIGHT', 'DDOWN')
PATH = 'kaihen/config/kaihen.ini'
LEGACY = 'kaihen/layeredfs/disabled'


def text(data):
    if len(data) > MAX_SIZE or b'\0' in data:
        raise ValueError('Invalid or oversized INI; original file left untouched')
    return data.decode('utf-8', errors='strict')


def entries(data):
    section = ''
    for line in text(data).split('\n'):
        value = re.split(r'(?:^|[ \t\r]);', line, maxsplit=1)[0].strip(' \t\r')
        if not value or value.startswith((';', '#')):
            continue
        if value.startswith('['):
            if value.endswith(']'):
                section = value[1:-1].strip(' \t\r')
                yield section, None, None
            continue
        elif '=' in value:
            key, value = value.split('=', 1)
            yield section, key.strip(' \t\r'), value.strip(' \t\r')


def inspect(data=b'', legacy=False):
    result = {'enabled': True, 'overrideKey': 'R', 'attach': False, 'games': {},
              'legacyDisabled': legacy, 'liveReadiness': 'unknown',
              'applies': 'next HEN start', 'invalidValues': []}
    game_sections = set()
    for section, key, value in entries(data):
        target = None
        if key is None:
            if re.fullmatch(r'game\.[0-9a-fA-F]{16}', section) and len(game_sections) < 64:
                game_sections.add(section[5:].lower())
            continue
        if (section, key) == ('layeredfs', 'enabled'):
            target = (result, 'enabled')
        elif (section, key) == ('modules', 'attach'):
            target = (result, 'attach')
        elif section.startswith('game.') and key == 'attach' and re.fullmatch(r'game\.[0-9a-fA-F]{16}', section):
            identity = section[5:].lower()
            if identity not in game_sections:
                continue
            game_sections.add(identity)
            target = (result['games'], identity)
        elif (section, key) == ('hbloader', 'override_key'):
            if value in BUTTONS:
                result['overrideKey'] = value
            else:
                result['invalidValues'].append(section + '.' + key)
        if target:
            if value in ('true', 'false', '1', '0'):
                target[0][target[1]] = value in ('true', '1')
            else:
                result['invalidValues'].append(section + '.' + key)
    if legacy:
        result['enabled'] = False
    return result


def edit(data, updates):
    original = text(data)
    newline = '\r\n' if '\r\n' in original else '\n'
    lines = original.splitlines(keepends=True)
    found, section = set(), ''
    for i, line in enumerate(lines):
        body = re.split(r'(?:^|[ \t\r]);', line, maxsplit=1)[0].strip(' \t\r\n')
        if body.startswith('[') and body.endswith(']'):
            section = body[1:-1].strip()
            continue
        match = re.match(r'^([ \t]*([^#;=\s]+)[ \t]*=[ \t]*)(.*?)([ \t]+;[^\r\n]*)?(\r?\n)?$', line)
        if not match:
            continue
        key = (section, match[2])
        if key in updates:
            lines[i] = match[1] + updates[key] + (match[4] or '') + (match[5] or '')
            found.add(key)
    # Appending a duplicate section is supported by upstream and avoids moving
    # or rewriting unrelated values, section comments and game-specific entries.
    additions = {}
    for (section, key), value in updates.items():
        if (section, key) not in found:
            additions.setdefault(section, []).append(key + ' = ' + value)
    result = ''.join(lines)
    for section, values in additions.items():
        if result and not result.endswith('\n'):
            result += newline
        result += newline + '[' + section + ']' + newline + newline.join(values) + newline
    encoded = result.encode('utf-8')
    text(encoded)
    return encoded


def change(data, legacy=False, *, enabled=None, override_key=None, attach=None, program_id=None):
    updates = {}
    for name, value in [('enabled', enabled), ('attach', attach)]:
        if value is not None and type(value) is not bool:
            raise ValueError(name + ' must be boolean')
    if legacy:
        updates['layeredfs', 'enabled'] = '0'
    if enabled is not None:
        updates['layeredfs', 'enabled'] = str(int(enabled))
    if override_key is not None:
        if override_key not in BUTTONS:
            raise ValueError('Unsupported override button')
        updates['hbloader', 'override_key'] = override_key
    if program_id is not None:
        if not re.fullmatch(r'(01|04)[0-9a-fA-F]{14}', program_id) or attach is None:
            raise ValueError('Game setting requires an observed 01/04 program ID and attach value')
        # Upstream accepts at most 64 game sections. Count actual sections,
        # including ones without attach, rather than only recognized settings.
        sections = re.findall(r'^\s*\[game\.([0-9a-fA-F]{16})\]', text(data), re.M)
        if program_id.lower() not in [s.lower() for s in sections] and len({s.lower() for s in sections}) >= 64:
            raise ValueError('At most 64 game sections are supported')
        section = next(('game.' + s for s in sections if s.lower() == program_id.lower()), 'game.' + program_id.lower())
    else:
        section = 'modules'
    if attach is not None:
        updates[section, 'attach'] = str(int(attach))
    return edit(data, updates)
