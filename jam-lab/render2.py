# Simple piano renderer for test listening: additive strings with natural decay, a soft hammer,
# two slightly detuned strings per note, a little room. No drums, no bass.
import sys, subprocess, numpy as np

SR = 32000

def piano_note(n, vel, length):
    f = 440.0 * 2 ** ((n - 69) / 12)
    a = (vel / 127.0) ** 1.7
    rel = 0.16
    L = int((length + rel + 0.05) * SR)
    t = np.arange(L) / SR
    B = 0.00035 * (1 + max(0, n - 60) / 30)          # string stiffness
    tau = 3.2 * 2 ** (-(n - 48) / 24)                 # low notes ring longer
    bright = 0.25 + 0.55 * a                          # harder = brighter
    sig = np.zeros(L)
    for k in range(1, 12):
        fk = k * f * np.sqrt(1 + B * k * k)
        if fk > SR / 2.3: break
        amp = (bright ** (k - 1)) / k ** 0.7
        dk = tau / (1 + 0.55 * (k - 1))
        env = 0.6 * np.exp(-t / (dk * 0.18)) + 0.4 * np.exp(-t / dk)   # fast then slow decay
        for det in (-0.7, 0.7):                       # two strings, cents
            sig += 0.5 * amp * env * np.sin(2 * np.pi * fk * (2 ** (det / 1200)) * t + k * 0.3)
    # hammer knock
    hk = int(0.012 * SR)
    noise = np.random.default_rng(n * 131 + vel).standard_normal(hk)
    noise = np.convolve(noise, np.ones(6) / 6, mode='same') * np.exp(-np.arange(hk) / (0.003 * SR))
    sig[:hk] += 0.06 * a * noise
    att = np.minimum(1, t / 0.003)
    k0 = int(length * SR)
    damp = np.ones(L)
    if k0 < L: damp[k0:] = np.exp(-(t[k0:] - t[k0]) / (rel / 4))
    return 0.11 * a * sig * att * damp

def render(csv, out):
    ev = [tuple(map(int, l.split(',')[:3])) for l in open(csv)]
    end = max(t for t, _, _ in ev) / 1000 + 2.5
    L = int(end * SR)
    left = np.zeros(L); right = np.zeros(L)
    on = {}
    for t, n, v in ev:
        if v: on[n] = (t, v)
        elif n in on:
            t0, vel = on.pop(n)
            s = piano_note(n, vel, max(0.04, (t - t0) / 1000))
            i = int(t0 / 1000 * SR); e = min(L, i + len(s))
            pan = 0.5 + (n - 64) / 80                 # low left, high right, like sitting at a piano
            left[i:e] += s[:e - i] * (1 - 0.6 * pan)
            right[i:e] += s[:e - i] * (0.4 + 0.6 * pan)
    # small room: decaying noise impulse response, mixed in lightly
    ir_len = int(1.1 * SR)
    rng = np.random.default_rng(3)
    ir = rng.standard_normal(ir_len) * np.exp(-np.arange(ir_len) / (0.28 * SR))
    ir[: int(0.012 * SR)] = 0
    ir /= np.sqrt(np.sum(ir ** 2))
    def conv(x, seed):
        n = 1 << int(np.ceil(np.log2(len(x) + ir_len)))
        r = np.roll(ir, seed)
        return np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(r, n), n)[: len(x)]
    wetL = conv(left, 0); wetR = conv(right, 37)
    left = left + 0.16 * wetL; right = right + 0.16 * wetR
    m = max(np.max(np.abs(left)), np.max(np.abs(right)), 1e-9)
    st = np.stack([left, right], 1) / m * 0.89
    pcm = (st * 32767).astype(np.int16)
    subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-f', 's16le', '-ar', str(SR), '-ac', '2', '-i', '-',
                    '-b:a', '160k', out], input=pcm.tobytes(), check=True)

if __name__ == '__main__':
    for a in sys.argv[1:]:
        src, dst = a.split('=')
        render(src, dst)
        print('ok', dst)
