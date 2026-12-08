import struct, sys, os

IMG = "/media/radxa/Ventoy/Radxa-orion-android14-r3.4-20251127-gpt.img"
SUPER_OFF = 1015808 * 512
SUPER_SIZE = 2147483648

f = open(IMG, "rb")
f.seek(SUPER_OFF + 4096)
geo = f.read(52)
magic, struct_size = struct.unpack_from("<II", geo, 0)
print("geo magic=%08x struct_size=%d" % (magic, struct_size))
checksum = geo[8:40]
max_size, slot_count, block_size = struct.unpack_from("<III", geo, 40)
print("metadata_max_size=%d slots=%d block_size=%d" % (max_size, slot_count, block_size))

slot0 = SUPER_OFF + 12288
f.seek(slot0)
hdr = f.read(256)
hmagic, major, minor, hsize = struct.unpack_from("<IHHI", hdr, 0)
print("hdr magic=%08x ver=%d.%d size=%d" % (hmagic, major, minor, hsize))
if hmagic != 0x414C5030:
    print("bad header magic"); sys.exit(1)
tables_size = struct.unpack_from("<I", hdr, 40)[0]
print("tables_size", tables_size)
# descriptors start at offset 44? header: magic4 major2 minor2 size4 csum32 tables_size4 tables_csum32 = 80
# LpMetadataHeader fields: magic(4) major(2) minor(2) header_size(4) header_checksum(32) tables_size(4) tables_checksum(32) = 80
def desc(off):
    o, n, es = struct.unpack_from("<III", hdr, off)
    return o, n, es
tables_off = slot0 + hsize
parts = desc(80)
exts = desc(92)
groups = desc(104)
bdevs = desc(116)
print("parts", parts, "exts", exts, "groups", groups, "bdevs", bdevs)

def table(off, n, es):
    f.seek(tables_off + off)
    return f.read(n * es)

part_data = table(*parts)
ext_data = table(*exts)
bdev_data = table(*bdevs)

partitions = []
for i in range(parts[1]):
    e = part_data[i*parts[2]:(i+1)*parts[2]]
    name = e[:36].split(b"\x00",1)[0].decode()
    attrs, first, num, grp = struct.unpack_from("<IIII", e, 36)
    partitions.append((name, first, num, attrs))

extents = []
for i in range(exts[1]):
    e = ext_data[i*exts[2]:(i+1)*exts[2]]
    num_sectors, target_type, target_data, target_source = struct.unpack_from("<QIQI", e, 0)
    extents.append((num_sectors, target_type, target_data))

for name, first, num, attrs in partitions:
    total = sum(extents[j][0] for j in range(first, first+num)) * 512
    print("PART %-24s extents=%d size=%.1f MB" % (name, num, total/1e6))
    for j in range(first, first+num):
        ns, tt, td = extents[j]
        print("     extent target_type=%d sectors=%d offset=%d" % (tt, ns, td))

# extract requested partitions
want = set(sys.argv[1:])
for name, first, num, attrs in partitions:
    if want and name not in want:
        continue
    out = "TEMP/%s.img" % name
    with open(out, "wb") as o:
        for j in range(first, first+num):
            ns, tt, td = extents[j]
            if tt != 0:
                continue
            f.seek(SUPER_OFF + td*512)
            left = ns*512
            while left:
                chunk = f.read(min(left, 8<<20))
                if not chunk: break
                o.write(chunk); left -= len(chunk)
    print("wrote", out, os.path.getsize(out))
f.close()
