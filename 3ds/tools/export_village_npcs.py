import json
import re
from pathlib import Path
root=Path('.')
classes=json.loads(Path('../.build/port/apk/assets/data/data_r').read_bytes().rstrip(b'\0'))[4]
manifest=json.loads(Path('../.build/export/manifest.json').read_text())['sprites']
npcs=[]
for group in range(2):
 for index,t in enumerate(classes[group]):
  model=int(t['name']) if group==0 else 6+index
  for o in t.get('Objs',[]):
   if int(o.get('gid',-1))!=209: continue
   props={p['name']:p['value'] for p in o.get('properties',[])}
   old_lady = o.get('type') == 'OldLady'
   text = "Cough, cough...I don't feel very good. I only wish I knew how my friend Pezo was doing. I haven't seen him in 8 years. He was captured during the rebellion. They would have sent him to jail. If you see him, please tell him that Doris misses him." if old_lady else str(props.get('Dialogue', ''))
   lines = [line for line in text.split('\n') if line]
   if not lines: continue
   name=o['name']; possible=['sNPC_OldLady'] if old_lady else [s for s in manifest if s.startswith('s'+name+'_')]
   if not possible: continue
   sprite=next((s for s in possible if s.endswith('_Down')),sorted(possible)[0])
   responses = [line for line in str(props.get('Response', '')).split('\n') if line]
   npcs.append((model,int(o['x']),int(o['y']),sprite,lines,responses))
variants=sorted({n[3] for n in npcs})
if len(npcs) > 64:
 raise ValueError('too many village NPCs for dialogue state')
lines_flat = []
records = []
for model,x,y,sprite,lines,responses in npcs:
 start = len(lines_flat)
 lines_flat.extend(line.encode('ascii', 'replace').decode() for line in lines)
 response_start = len(lines_flat)
 lines_flat.extend(line.encode('ascii', 'replace').decode() for line in responses)
 records.append((model, x, y, variants.index(sprite), start, len(lines), response_start, len(responses)))
h='/* Extracted from the original village room templates. */\n#ifndef VILLAGE_NPCS_H\n#define VILLAGE_NPCS_H\ntypedef struct { short model, x, y, sprite, first, count, response_first, response_count; } VillageNpc;\nstatic const char *const VILLAGE_DIALOGUE[] = {\n'
for line in lines_flat:
 h+='    '+json.dumps(line)+',\n'
h+='};\nstatic const VillageNpc VILLAGE_NPCS[] = {\n'
for model,x,y,sprite,start,count,response_start,response_count in records:
 h+='    { %d, %d, %d, %d, %d, %d, %d, %d },\n'%(model,x,y,sprite,start,count,response_start,response_count)
h+='};\n#define VILLAGE_NPC_COUNT (sizeof VILLAGE_NPCS / sizeof VILLAGE_NPCS[0])\n#endif\n'
(root/'source/village_npcs.h').write_text(h)
p=root/'sprites.txt'
existing = [line for line in p.read_text().splitlines() if not line.startswith('village_npc_')]
cut = next((i for i, line in enumerate(existing) if line.startswith('village_walk_')), len(existing))
npc_lines = ['village_npc_%d %s_0' % (i, name) for i, name in enumerate(variants)]
p.write_text('\n'.join(existing[:cut] + npc_lines + existing[cut:]) + '\n')
p=root/'source/sprites.h'
s=p.read_text(); anchor='X(village_object_170_0)'; start=s.index(anchor)+len(anchor); end=s.index('\n\n#define SPRITE_ENUM', start)
aliases = [line.split()[0] for line in (root/'sprites.txt').read_text().splitlines() if line.strip() and not line.lstrip().startswith('#')]
extra = aliases[aliases.index('village_object_170_0') + 1:]
tail = ' \\\n\t' + ' '.join('X('+name+')' for name in extra)
p.write_text(s[:start]+tail+s[end:])
print(len(npcs),'NPCs',len(variants),'sprites')
