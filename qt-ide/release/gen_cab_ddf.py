import os

PAYLOAD = r"H:\mtg\qt-ide\release\payload"
DDF = r"H:\mtg\qt-ide\release\BlockFlow.cab.ddf"

lines = []
lines.append(".OPTION EXPLICIT")
lines.append(".Set CabinetNameTemplate=BlockFlow.cab")
lines.append(".Set DiskDirectory1=H:\\mtg\\qt-ide\\release")
lines.append(".Set MaxDiskSize=0")
lines.append(".Set Cabinet=on")
lines.append(".Set Compress=on")
lines.append(".Set CompressionType=MSZIP")
lines.append(".Set RptFileName=NUL")
lines.append("")

count = 0
for root, dirs, files in os.walk(PAYLOAD):
    dirs.sort()
    files.sort()
    for f in files:
        full = os.path.join(root, f)
        rel = os.path.relpath(full, PAYLOAD)
        # CAB internal names use backslashes
        internal = rel.replace("/", "\\")
        lines.append('"%s" "%s"' % (full, internal))
        count += 1

with open(DDF, "w", encoding="ascii") as fp:
    fp.write("\n".join(lines) + "\n")

print("DDF written:", DDF)
print("files:", count)
