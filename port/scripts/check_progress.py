#!/usr/bin/env python3
"""check_progress.py LOG [LOG...]: which of the 52 boot checkpoint lines (config/boot-checkpoints.txt, or the file
named by $CHECKPOINTS) appear in the given log(s), and how many appear in order. The checkpoints are lines of a
Server.log written under Proton by the same build. Variable parts (times, dates, paths, hardware, user names)
are ignored: each checkpoint is matched by its stable prefix (text before the first ':', '=' or '<' or
digit-bearing word, at least the first word), after removing a leading '[net hh:mm:ss.mmm] ' / '<hh:mm:ss> '
prefix from log lines. In the published table the machine-specific parts (processor, memory and display figures,
uptime, user and host name, paths) are written as placeholders in angle brackets, such as <n> or <user>; they
fall in the ignored part of each line."""
import os, re, sys
CP = os.environ.get('CHECKPOINTS') or os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                                   'config', 'boot-checkpoints.txt')
def norm(l):
    l = l.rstrip('\r\n')
    l = re.sub(r'^\s*<\d\d:\d\d:\d\d>\s?', '', l)
    l = re.sub(r'^\[net \d\d:\d\d:\d\d\.\d+\]\s*', '[net] ', l)
    l = re.sub(r'\$\d', '', l)            # console colour codes
    return l.strip()
def key(c):
    c = norm(c)
    m = re.match(r'^(.*?)(?=[:=<]|\b\S*\d)', c)
    k = (m.group(1) if m else c).strip()
    if len(k) < 4:
        k = c.split()[0] if c.split() else c
    if c.startswith('[net]') and 'network hostname' not in c and 'ip:' in c: k = '[net]   ip:'
    if c.startswith('[net] network hostname'): k = '[net] network hostname'
    if c.startswith('Log Started at'): k = 'Log Started at'   # the date differs from run to run
    if c.startswith('Intel(R)') or 'Count:' in c: k = '__CPU__'
    if 'MB physical memory installed' in c: k = '__MEM__'
    if c.startswith("[PlayerProfiles] Login of user") or c.startswith("[GameProfiles]: Successfully activated"):
        k = '__USER__' + re.sub(r"'[^']*'", "'*'", c)   # the Windows user name differs (steamuser / Player)
    return k
def main():
    cps = [l for l in open(CP, encoding='utf-8', errors='replace').read().splitlines() if l.strip()]
    lines = []
    for f in sys.argv[1:]:
        lines += [norm(l) for l in open(f, encoding='utf-8', errors='replace')]
    pos = 0; inorder = 0; anywhere = 0
    for c in cps:
        k = key(c)
        if k == '__CPU__':
            hit = lambda l: '[Count:' in l and 'Features' in l
        elif k == '__MEM__':
            hit = lambda l: 'MB physical memory installed' in l
        elif k.startswith('__USER__'):
            hit = lambda l, k=k[8:]: re.sub(r"'[^']*'", "'*'", l) == k
        elif k.startswith('[net]   ip'):
            hit = lambda l: l.startswith('[net]') and ' ip:' in l
        else:
            hit = lambda l, k=k: l.startswith(k)
        idx = next((i for i in range(pos, len(lines)) if hit(lines[i])), None)
        found = idx is not None or any(hit(l) for l in lines)
        anywhere += found
        if idx is not None:
            inorder += 1; pos = idx + 1; mark = 'OK   '
        else:
            mark = 'late ' if found else 'MISS '
        print(mark, c[:110])
    print('checkpoints: %d of %d in order, %d of %d anywhere' % (inorder, len(cps), anywhere, len(cps)))
main()
