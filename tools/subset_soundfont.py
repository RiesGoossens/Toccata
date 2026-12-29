"""Copy chosen presets of an SF2/SF3 SoundFont into a new, smaller file.

Usage: python subset_soundfont.py IN OUT BANK:PROGRAM [BANK:PROGRAM ...] [--velocity N]

With --velocity, only the loudness layers that play at that MIDI velocity are kept, and they are
used for every velocity.
"""
import argparse
import struct

SIZES = {"phdr": 38, "pbag": 4, "pmod": 10, "pgen": 4,
         "inst": 22, "ibag": 4, "imod": 10, "igen": 4, "shdr": 46}
GEN_INSTRUMENT, GEN_VELOCITY_RANGE, GEN_SAMPLE = 41, 44, 53
SF3_COMPRESSED = 0x10


def chunks(data, pos, end):
    while pos < end:
        name, size = struct.unpack_from("<4sI", data, pos)
        yield name.decode("latin-1"), pos + 8, size
        pos += 8 + size
        # Chunks should be padded to an even size, but some writers skip that.
        if size & 1 and data[pos:pos + 1] == b"\0":
            pos += 1


def chunk(name, body):
    return name.encode() + struct.pack("<I", len(body)) + body + b"\0" * (len(body) & 1)


def main(src, dst, wanted, velocity=None):
    data = open(src, "rb").read()
    info, smpl_at, tables = b"", 0, {}
    for _, at, size in chunks(data, 12, len(data)):
        kind = data[at:at + 4].decode()
        if kind == "INFO":
            info = data[at:at + size]
        for name, a, n in chunks(data, at + 4, at + size):
            if name == "smpl":
                smpl_at = a
            if name in SIZES:
                step = SIZES[name]
                tables[name] = [data[i:i + step] for i in range(a, a + n, step)]

    out = {name: [] for name in SIZES}
    smpl = bytearray()
    sample_map, inst_map = {}, {}

    def add_sample(old):
        if old in sample_map:
            return sample_map[old]
        rec = tables["shdr"][old]
        name, start, end, ls, le, rate, key, corr, link, kind = struct.unpack("<20sIIIIIBbHH", rec)
        new = sample_map[old] = len(out["shdr"])
        out["shdr"].append(None)
        at = len(smpl)
        if kind & SF3_COMPRESSED:  # byte offsets, loop relative to the sample
            smpl.extend(data[smpl_at + start:smpl_at + end])
            s, e = at, len(smpl)
        else:  # 16-bit sample offsets, 46 zero samples after each one
            smpl.extend(data[smpl_at + 2 * start:smpl_at + 2 * end])
            s, e = at // 2, len(smpl) // 2
            ls, le = ls - start + s, le - start + s
            smpl.extend(b"\0" * 92)
        new_link = add_sample(link) if kind & 0x6 else 0
        out["shdr"][new] = struct.pack("<20sIIIIIBbHH", name, s, e, ls, le, rate, key, corr, new_link, kind)
        return new

    def add_zones(prefix, first, last, link_gen, resolve):
        for z in range(first, last):
            g0, m0 = struct.unpack("<HH", tables[prefix + "bag"][z])
            g1, m1 = struct.unpack("<HH", tables[prefix + "bag"][z + 1])
            gens = []
            silent = False
            for rec in tables[prefix + "gen"][g0:g1]:
                op, amount = struct.unpack("<HH", rec)
                if op == GEN_VELOCITY_RANGE and velocity is not None:
                    silent = not (amount & 0xff) <= velocity <= (amount >> 8)
                if silent:
                    break
                if op == GEN_VELOCITY_RANGE and velocity is not None:
                    continue
                gens.append(struct.pack("<HH", op, resolve(amount) if op == link_gen else amount))
            if silent:
                continue
            out[prefix + "bag"].append(struct.pack("<HH", len(out[prefix + "gen"]), len(out[prefix + "mod"])))
            out[prefix + "gen"] += gens
            out[prefix + "mod"] += tables[prefix + "mod"][m0:m1]

    def bag(table, i, at):
        return struct.unpack_from("<H", tables[table][i], at)[0]

    presets = []
    for i, rec in enumerate(tables["phdr"][:-1]):
        program, bank = struct.unpack_from("<HH", rec, 20)
        if (bank, program) in wanted:
            presets.append(i)
            print("preset", bank, program, rec[:20].split(b"\0")[0].decode())
    insts = []
    for i in presets:
        def note_inst(old):
            if old not in inst_map:
                inst_map[old] = len(insts)
                insts.append(old)
            return inst_map[old]
        rec = tables["phdr"][i]
        out["phdr"].append(rec[:24] + struct.pack("<H", len(out["pbag"])) + rec[26:])
        add_zones("p", bag("phdr", i, 24), bag("phdr", i + 1, 24), GEN_INSTRUMENT, note_inst)
    for i in insts:
        out["inst"].append(tables["inst"][i][:20] + struct.pack("<H", len(out["ibag"])))
        add_zones("i", bag("inst", i, 20), bag("inst", i + 1, 20), GEN_SAMPLE, add_sample)

    # Keep every chunk at an even size: TinySoundFont does not skip padding bytes.
    if len(smpl) & 1:
        smpl.append(0)
    if len(info) & 1:
        info += b"\0"

    # Terminal records.
    out["phdr"].append(b"EOP".ljust(20, b"\0") + struct.pack("<HHHIII", 0, 0, len(out["pbag"]), 0, 0, 0))
    out["inst"].append(b"EOI".ljust(20, b"\0") + struct.pack("<H", len(out["ibag"])))
    for p in "pi":
        out[p + "bag"].append(struct.pack("<HH", len(out[p + "gen"]), len(out[p + "mod"])))
        out[p + "gen"].append(b"\0" * 4)
        out[p + "mod"].append(b"\0" * 10)
    out["shdr"].append(b"EOS".ljust(46, b"\0"))

    order = ["phdr", "pbag", "pmod", "pgen", "inst", "ibag", "imod", "igen", "shdr"]
    body = (b"sfbk" + chunk("LIST", info)
            + chunk("LIST", b"sdta" + chunk("smpl", bytes(smpl)))
            + chunk("LIST", b"pdta" + b"".join(chunk(n, b"".join(out[n])) for n in order)))
    open(dst, "wb").write(chunk("RIFF", body))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("source")
    parser.add_argument("target")
    parser.add_argument("presets", nargs="+", metavar="BANK:PROGRAM")
    parser.add_argument("--velocity", type=int)
    args = parser.parse_args()
    main(args.source, args.target,
         {tuple(int(n) for n in p.split(":")) for p in args.presets}, args.velocity)
