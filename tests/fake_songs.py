"""fake_songs.py <data> <seconds>: very short songs for the tests of the music players (only what tests/stubs/silent reads: a first and a last page)."""
import os, struct, sys
data, secs = sys.argv[1], float(sys.argv[2])
def page(kind, granule, body): return b'OggS\0' + bytes([kind]) + struct.pack('<qIIIB', granule, 7, 0, 0, 1) + bytes([len(body)]) + body
out = os.path.join(data, sys.argv[3] if len(sys.argv) > 3 else 'sdmc/3ds/va11ds/audio'); os.makedirs(out, exist_ok=True)
song = page(2, 0, b'\1vorbis' + struct.pack('<IBIiiiBB', 0, 2, 44100, 0, 0, 0, 0xb8, 1)) + page(4, int(44100 * secs), b'\0' * 30)
for line in open(os.path.join(data, 'romfs', 'audio.tsv'), encoding='utf-8'):
    c = line.split('\t')
    if c[0] == 'music': open(os.path.join(out, c[1] + '.ogg'), 'wb').write(song)
