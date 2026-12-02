#!/usr/bin/env python3
"""Build the self-contained preview page (gauge page + fake box) for the Artifact.
usage: build_preview.py <repo dir with index.html> <fakebox.js> <out.html>"""
import sys
repo, fake, out = sys.argv[1:4]
s = open(repo + '/index.html').read(); fk = open(fake).read()
for a in ['<link rel="manifest" href="manifest.webmanifest">\n', '<link rel="icon" href="icon-192.png">\n',
          '<link rel="apple-touch-icon" href="icon-192.png">\n',
          "if ('serviceWorker' in navigator) navigator.serviceWorker.register('sw.js').catch(() => {});"]:
    assert s.count(a) == 1, a
    s = s.replace(a, '')
i = s.index('<script>')
s = s[:i] + '<script>\n' + fk + '\nFAKEBOX.filesMs = 20000;   // preview: the "box" comes back to Bluetooth after 20 s\n</script>\n' + s[i:]
open(out, 'w').write(s)
print('wrote', out)
