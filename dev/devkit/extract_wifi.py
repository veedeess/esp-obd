#!/usr/bin/env python3
"""Pull the HTML out of webpage.h (raw string) so the WiFi page can be tested in a browser.
usage: extract_wifi.py <webpage.h> <out.html>"""
import sys
s = open(sys.argv[1]).read()
a = s.index('R"rawliteral(') + len('R"rawliteral('); b = s.rindex(')rawliteral"')
open(sys.argv[2], 'w').write(s[a:b])
