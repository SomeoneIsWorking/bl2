"""Charge perf samples in translated code to guest blocks.

A run with BL2_PERF_MAP=1 writes /tmp/perf-<pid>.map. perf does not read it for the JIT's memfd
mapping, so this matches each sample's IP against it instead.

usage: uv run --no-project python tools/perf_blocks.py PERF_DATA MAP [START% END%]
  PERF_DATA  from `perf record -e cpu-clock:u` of bl2native
  START% END%  a time window, as perf script --time takes it
"""
import bisect, collections, subprocess, sys
data, mapfile = sys.argv[1], sys.argv[2]
ranges = {}
for line in open(mapfile):
    a, n, name = line.split()
    ranges[int(a, 16)] = (int(n, 16), name)  # the last range at an address wins
starts = sorted(ranges)
args = ["perf", "script", "-i", data, "-F", "ip,dso"]
if len(sys.argv) > 3:
    args += ["--time", f"{sys.argv[3]}-{sys.argv[4]}"]
out = subprocess.run(args, capture_output=True, text=True).stdout
hits = collections.Counter(); total = jit = 0
for line in out.splitlines():
    parts = line.split()
    if len(parts) < 2: continue
    total += 1
    if "jitcommon" not in line: continue
    jit += 1
    ip = int(parts[0], 16)
    i = bisect.bisect_right(starts, ip) - 1
    if i >= 0 and ip < starts[i] + ranges[starts[i]][0]:
        hits[ranges[starts[i]][1]] += 1
    else:
        hits["(stubs)"] += 1
print(f"{total} samples, {jit} in JIT code ({100*jit/total:.1f}%)")
for name, n in hits.most_common(30):
    print(f"{100*n/total:6.2f}%  {name}")
