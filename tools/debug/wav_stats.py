"""Per-second RMS / peak / clipping / channel balance of a 16-bit PCM WAV (to verify game audio output)."""
import wave, array, math, sys

w = wave.open(sys.argv[1], 'rb')
ch, sw, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
print('channels', ch, 'width', sw, 'rate', rate, 'seconds %.1f' % (n / rate))
data = array.array('h', w.readframes(n))
step = rate * ch
silent = 0
for sec in range(0, n // rate, 5):
    seg = data[sec * step:(sec + 5) * step]
    if not seg:
        break
    l, r = seg[0::2], seg[1::2]
    rms = lambda s: math.sqrt(sum(x * x for x in s) / max(1, len(s)))
    peak = max(abs(x) for x in seg)
    clip = sum(1 for x in seg if abs(x) >= 32767)
    rl, rr = rms(l), rms(r)
    if rl + rr < 50:
        silent += 1
    print('t=%4ds frame~%5d  rmsL %6.0f rmsR %6.0f  peak %5d  clip %d' % (sec, sec * 60, rl, rr, peak, clip))
print('silent 5s-blocks:', silent)
