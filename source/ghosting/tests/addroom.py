"""Append or replace a room in src/levels.h:  addroom.py <slot-or-'new'> <solid_frames> "<EN hint>" "<TR hint>" < map.txt"""
import sys, re
slot, solid, en, tr = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
rows = [l.rstrip('\n') for l in sys.stdin if l.strip()]
assert len(rows) == 17 and all(len(r) == 20 for r in rows), [len(r) for r in rows]
assert sum(r.count('P') for r in rows) == 1 and sum(r.count('E') for r in rows) == 1
body = '{{\n' + ',\n'.join('"%s"' % r for r in rows) + '},\n{"%s","%s"},%d},\n' % (en, tr, solid)
s = open('src/levels.h').read()
start = s.index('static const Room rooms[] = {\n') + len('static const Room rooms[] = {\n')
end = s.index('};\n#define NROOMS')
entries = re.split(r'(?=/\* \d+ - )', s[start:end])
entries = [e for e in entries if e.strip()]
if slot == 'new':
    entries.append('/* 0 - %s */\n' % en.lower() + body)
else:
    i = int(slot) - 1
    entries[i] = '/* 0 - %s */\n' % en.lower() + body
entries = [re.sub(r'^/\* \d+ - ', '/* %d - ' % (k + 1), e) for k, e in enumerate(entries)]
open('src/levels.h', 'w').write(s[:start] + ''.join(entries) + s[end:])
print('rooms:', len(entries))
