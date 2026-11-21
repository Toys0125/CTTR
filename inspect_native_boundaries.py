"""Read-only inventory of identified library names for host API migration."""
import json
from pathlib import Path

p = Path(__file__).parent / 'analysis/func_id/identified_functions.json'
data = json.loads(p.read_text())
print('identification shape', type(data).__name__)
if isinstance(data, dict):
    print('top-level keys', list(data)[:12])
    data = data.get('functions', data)
if isinstance(data, dict):
    data = list(data.values())
matches = []
for item in data:
    if not isinstance(item, dict):
        continue
    name = str(item.get('name', item.get('identified_name', '')))
    if any(s in name.lower() for s in ('directsound', 'dsound', 'd3ddevice', 'soundbuffer', 'xaudio')):
        matches.append(item)
print('named graphics/audio boundaries', len(matches))
for item in matches[:30]:
    print(item)
if data:
    print('sample fields', list(data[0]) if isinstance(data[0],dict) else str(data[0])[:200])
strings = json.loads((p.parents[1] / 'disasm/strings.json').read_text())
print('string shape',type(strings).__name__)
if isinstance(strings,dict):
    print('string keys',list(strings)[:8])
    strings = strings.get('strings',strings)
if isinstance(strings,dict):
    strings = list(strings.values())
audio_strings = [s for s in strings if any(k in str(s).lower() for k in ('dsound', 'directsound', 'soundbuffer', 'soundstream'))]
print('audio strings',len(audio_strings))
for s in audio_strings[:30]:
    print(s)
