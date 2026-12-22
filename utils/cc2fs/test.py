from ccvf import CCVFImage
from sectors import SectorImage

image = CCVFImage.load("../../data/disks/action_collection.ccvf")
disk = SectorImage.from_ccvf(image)

assert len(disk.sectors) == 400
assert all(len(data) == 128 for data in disk.sectors.values())

sector0 = disk.read_sector(0)

print(f"Sectors: {len(disk.sectors)}")
print(f"Sector 0: {sector0[:32].hex(' ')}")
print(f"Volume label area: {sector0[2:12]!r}")