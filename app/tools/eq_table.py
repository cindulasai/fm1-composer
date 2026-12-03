"""US-89: fx.c's EQ_LO / EQ_HI tables: RBJ shelving biquads (Audio EQ Cookbook, S = 1) at 200 Hz (BASS) and 3 kHz
(TREBLE), -12..+12 dB in 1 dB steps, FS 44100, coefficients b0 b1 b2 a1 a2 normalised by a0 in Q28.
Run: python tools/eq_table.py (prints the two tables as fx.c has them)."""
import math

FS = 44100


def shelf(kind, f0, g, s=1.0):
    a_ = 10 ** (g / 40)
    w = 2 * math.pi * f0 / FS
    c, sn = math.cos(w), math.sin(w)
    al = sn / 2 * math.sqrt((a_ + 1 / a_) * (1 / s - 1) + 2)
    sa = 2 * math.sqrt(a_) * al
    if kind == "lo":
        b = [a_ * ((a_ + 1) - (a_ - 1) * c + sa), 2 * a_ * ((a_ - 1) - (a_ + 1) * c), a_ * ((a_ + 1) - (a_ - 1) * c - sa)]
        a = [(a_ + 1) + (a_ - 1) * c + sa, -2 * ((a_ - 1) + (a_ + 1) * c), (a_ + 1) + (a_ - 1) * c - sa]
    else:
        b = [a_ * ((a_ + 1) + (a_ - 1) * c + sa), -2 * a_ * ((a_ - 1) + (a_ + 1) * c), a_ * ((a_ + 1) + (a_ - 1) * c - sa)]
        a = [(a_ + 1) - (a_ - 1) * c + sa, 2 * ((a_ - 1) - (a_ + 1) * c), (a_ + 1) - (a_ - 1) * c - sa]
    return [x / a[0] for x in b], [x / a[0] for x in a]


def q28(x):
    return int(round(x * (1 << 28)))


def main():
    for kind, f0 in (("lo", 200), ("hi", 3000)):
        rows = []
        for g in range(-12, 13):
            b, a = shelf(kind, f0, g)
            rows.append("{%d, %d, %d, %d, %d}" % (q28(b[0]), q28(b[1]), q28(b[2]), q28(a[1]), q28(a[2])))
        print(kind)
        for i in range(0, 25, 2):
            print("    " + ", ".join(rows[i:i + 2]) + ",")


if __name__ == "__main__":
    main()
