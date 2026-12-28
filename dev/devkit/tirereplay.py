#!/usr/bin/env python3
"""Low tire warning (firmware v44): runs the sketch's own code on recordings, with a made-up soft tire on each corner.
  usage: tirereplay.py <sketch.ino> <learn.rec> <check.rec>      (needs g++; both recordings on the same tires)
Short recordings are looped until there is enough steady driving."""
import os, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recparse import parse

ino, learn, check = sys.argv[1:4]
s = open(ino, encoding='utf-8').read()
def cut(a, b):
    i = s.index(a)
    return s[i:s.index(b, i)]
d = tempfile.mkdtemp()
for name, rec in (('learn', learn), ('check', check)):
    with open(f'{d}/{name}.bin', 'wb') as f:
        for t, i, b in parse(rec)[3]:
            if i in (0x4B0, 0x091, 0x090, 0x190, 0x211, 0x433) and t >= 0:
                f.write(struct.pack('<IHBB8s', int(t * 1000), i, len(b), 0, bytes(b).ljust(8, b'\0')))
STUB = r'''
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
using namespace std;
#define DEG_TO_RAD 0.017453292519943295
uint32_t MS = 1000;
struct { uint8_t tpOn = 1, tpLim = 25, demo = 0; } cfg;
@FIT@
struct { size_t getBytesLength(const char*) { return 0; } void getBytes(const char*, void*, size_t) {} void putBytes(const char*, void*, size_t) {} } prefs;
struct { void println(const char*) {} } Serial;
void recText(uint8_t, const char* t, int) { if (strncmp(t, "Tires: front", 12)) printf("  [%7.1f s] %s\n", MS / 1000.0, t); }
float whl[4], lonG = 0, yawZero = 32550, pv[4]; enum { P_SPD = 1 };
uint32_t whlT = 0, yaw2T = 0, b190T = 0, hbT = 0, slipT[2], slipN[2]; uint16_t yaw2Raw = 32550; uint8_t b190 = 0, hbRaw = 0; bool slipRow[2];
bool fresh(int, uint32_t = 0) { return true; } bool gOk() { return true; }
bool brakeOn() { return b190T && MS - b190T < 500 && ((b190 >> 6) & 1); } bool hbOn() { return hbT && MS - hbT < 3000 && (hbRaw & 1); }
TireFit tireFit = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}; bool tpGood = false, tpHave = false; float tpDa = 0, tpDb = 0;
@CODE@
struct F { uint32_t t; uint16_t id; uint8_t n, x; uint8_t d[8]; };
float soft[4];
void play(string fn) {
  vector<F> v; F q; FILE* f = fopen(fn.c_str(), "rb"); while (fread(&q, 16, 1, f) == 1) v.push_back(q); fclose(f);
  uint32_t base = MS + 5000, stop = 0;
  for (auto& m : v) {
    MS = base + m.t;
    if (m.id == 0x4B0) {
      for (int k = 0; k < 4; k++) whl[k] = (((m.d[k * 2] << 8) | m.d[k * 2 + 1]) - 10000) * (0.621371f / 100) * (1 + soft[k] / 100);
      whlT = MS; pv[P_SPD] = whl[2]; if (tpGood) tireSee();
    } else if (m.id == 0x091) {
      yaw2Raw = (m.d[4] << 8) | m.d[5]; yaw2T = MS;
      if (whlT && whl[2] < .1 && whl[3] < .1) { if (!stop) stop = MS; else if (MS - stop > 1000) yawZero += (yaw2Raw - yawZero) * .01f; } else stop = 0;
    } else if (m.id == 0x090) lonG += .3f * ((((m.d[6] << 8) | m.d[7]) - 6110) / 1024.f - lonG);
    else if (m.id == 0x190) { b190 = m.d[2]; b190T = MS; }
    else if (m.id == 0x211) slipSee(m.d[4], MS);
    else if (m.id == 0x433) { hbRaw = m.d[3]; hbT = MS; }
    tireTick(MS);
  }
}
int main(int, char** a) {
  string L = string(a[1]) + "/learn.bin", C = string(a[1]) + "/check.bin"; const char* W[4] = {"FL", "FR", "RL", "RR"};
  tireReset(1); for (int i = 0; i < 80 && tireFit.st == 1; i++) play(L);
  if (tireFit.st != 2) { puts("not enough steady driving to learn from"); return 1; }
  TireFit keep = tireFit; int bad = 0;
  for (float x : {0.f, .15f, .3f, .4f, .6f}) for (int k = 0; k < (x ? 4 : 1); k++) {
    tireFit = keep; tpRn = tpSn = 0; tpHave = false; for (float& q : soft) q = 0; soft[k] = x;
    for (int i = 0; i < 80 && tpRn < 5; i++) play(C);
    int want = x < .25f ? 0 : 1 << k; bad += tireFit.warn != want;
    printf("%s %+.2f %%: front %+.3f rear %+.3f -> warning %d %s\n", x ? W[k] : "no change", x, tpDa, tpDb, tireFit.warn, tireFit.warn == want ? "ok" : "WRONG");
  }
  return bad > 0;
}
'''
code = cut('void slipSee(uint8_t b4', '// seconds as text') + cut('const int   TP_SEC', 'void handleTires()')
open(f'{d}/t.cpp', 'w').write(STUB.replace('@FIT@', cut('struct TireFit {', 'struct ShiftPt')).replace('@CODE@', code))
subprocess.run(['g++', '-O2', '-w', '-o', f'{d}/t', f'{d}/t.cpp'], check=True)
sys.exit(subprocess.run([f'{d}/t', d]).returncode)
